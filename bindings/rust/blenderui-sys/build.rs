//! Builds the C kit (kit + gpu + core) with the project's own CMake files and
//! links it statically. Set `BUI_SOURCE_DIR` to build from another checkout;
//! published crates carry the sources in `csrc/`.

use std::path::PathBuf;

/// One row of features.json (one feature per line): its name and CMake option.
fn feature_row(line: &str) -> Option<(&str, &str)> {
    let field = |key: &str| {
        let at = line.find(&format!("\"{key}\": \""))? + key.len() + 5;
        line[at..].split('"').next()
    };
    Some((field("name")?, field("option")?))
}

fn main() {
    // docs.rs: rustdoc links nothing, so skip the C build (its sandbox may lack
    // the toolchain, and the build takes long)
    if std::env::var_os("DOCS_RS").is_some() {
        return;
    }
    let manifest = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    // BUI_SOURCE_DIR, else the repository around this crate, else the sources
    // vendored into the published crate (`csrc/`, see scripts/vendor_c.py)
    let root = std::env::var("BUI_SOURCE_DIR").map(PathBuf::from).unwrap_or_else(|_| {
        let repo = manifest.join("../../..");
        if repo.join("kit/include/BUI_kit.h").exists() { repo } else { manifest.join("csrc") }
    });
    let root = root.canonicalize().expect("BUI source tree not found (set BUI_SOURCE_DIR)");
    // Windows canonical paths are \\?\C:\...; compilers' /FI and -include can't take them.
    let root = PathBuf::from(root.to_string_lossy().trim_start_matches(r"\\?\").to_string());

    // Text: the portable engine (embedded Inter, GPU Slug glyphs) everywhere;
    // the `gdi-text` feature or BUI_TEXT_GDI=1 selects GDI on Windows.
    let gdi = std::env::var("CARGO_FEATURE_GDI_TEXT").is_ok()
        || std::env::var("BUI_TEXT_GDI").map(|v| v == "1").unwrap_or(false);
    println!("cargo:rerun-if-env-changed=BUI_TEXT_GDI");
    // `imgui`: Dear ImGui on BUI + its C API (C++), built by the same CMake project
    let imgui = std::env::var("CARGO_FEATURE_IMGUI").is_ok();
    let mut config = cmake::Config::new(&root);
    let target = std::env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    let vulkan = target == "windows" && std::env::var_os("CARGO_FEATURE_VULKAN").is_some();
    println!("cargo:rerun-if-env-changed=VULKAN_SDK");
    let wasi = std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("wasi");
    println!("cargo:rerun-if-env-changed=WASI_SYSROOT");
    if wasi {
        // WebAssembly: clang with the WASI sysroot (WASI_SYSROOT names it), no threads, no window system
        config.define("CMAKE_TOOLCHAIN_FILE", root.join("platform/wasm/wasi.cmake"));
        println!("cargo:rerun-if-changed={}", root.join("platform/wasm").display());
    }
    // The optional parts (features.json, the one table): each cargo feature is
    // its CMake option, ON exactly when the feature is.
    let table = std::fs::read_to_string(root.join("features.json")).expect("features.json");
    let manifest_toml = std::fs::read_to_string(manifest.join("Cargo.toml")).expect("Cargo.toml");
    for (name, option) in table.lines().filter_map(feature_row) {
        assert!(
            manifest_toml.lines().any(|l| l.starts_with(name) && l[name.len()..].trim_start().starts_with('=')),
            "features.json has `{name}`: add it to blenderui-sys's (and blenderui's) [features]"
        );
        let on = std::env::var_os(format!("CARGO_FEATURE_{}", name.to_uppercase().replace('-', "_"))).is_some()
            // Like the OS-specific image/shell features, cargo --all-features remains portable.
            // The Vulkan C backend and its typed hosting API currently exist only on Windows.
            && (name != "vulkan" || vulkan);
        config.define(option, if on { "ON" } else { "OFF" });
    }
    println!("cargo:rerun-if-changed={}", root.join("features.json").display());
    // Android: the NDK's toolchain file (CMAKE_TOOLCHAIN_FILE in the environment, see
    // platform/android/build.py) takes its ABI from CMake variables, not from the target triple
    if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("android") {
        let abi = match std::env::var("CARGO_CFG_TARGET_ARCH").unwrap_or_default().as_str() {
            "aarch64" => "arm64-v8a",
            "arm" => "armeabi-v7a",
            "x86" => "x86",
            _ => "x86_64",
        };
        config.define("ANDROID_ABI", abi);
        config.define("ANDROID_PLATFORM", std::env::var("ANDROID_PLATFORM").unwrap_or_else(|_| "android-26".into()));
        println!("cargo:rerun-if-env-changed=ANDROID_PLATFORM");
    }
    let dst = config
        .define("BUI_TEXT_GDI", if gdi { "ON" } else { "OFF" })
        .define("BUI_SLUG", if std::env::var("CARGO_FEATURE_SLUG").is_ok() { "ON" } else { "OFF" })
        .define("BUI_BUILD_TESTS", "OFF")
        .define("BUI_BUILD_EXAMPLES", "OFF")
        .define("BUI_BUILD_PYTHON_BINDINGS", "OFF")
        .define("BUI_BUILD_UI", "OFF")
        .define("BUI_BUILD_QT_BACKEND", "OFF")
        // Android: the NDK's bitcode is not rustc's (the Rust side does its own LTO)
        .define("BUI_ANDROID_LTO", "OFF")
        .define("BUI_BUILD_ANDROID_APP", "OFF") // cargo builds only the kit; the shell links it
        // `a11y`: this crate links bui-a11y (a dependency), so CMake doesn't build it with cargo
        .define("BUI_A11Y_CARGO", "OFF")
        .define("BUI_IMGUI_BLENDER_WIDGETS", if std::env::var("CARGO_FEATURE_IMGUI_BLENDER_WIDGETS").is_ok() { "ON" } else { "OFF" })
        // Always optimized; on MSVC also the release C runtime Rust links.
        .profile("Release")
        .build_target(if imgui { "bui_cimgui" } else { "bui_kit" })
        .build();

    let build = dst.join("build");
    if vulkan {
        // Use the SDK already resolved by CMake, rather than a second platform/toolchain recipe.
        // The tiny probe lets Rust tests compare every hosting struct's actual C ABI.
        let cache = std::fs::read_to_string(build.join("CMakeCache.txt")).expect("CMake cache");
        let headers = cache.lines().find_map(|line| line.strip_prefix("Vulkan_INCLUDE_DIR:PATH="))
            .expect("CMake resolved Vulkan headers");
        cc::Build::new()
            .file(manifest.join("src/vulkan_abi.c"))
            .include(root.join("gpu/include"))
            .include(root.join("core/include"))
            .include(headers)
            .compile("bui_rust_vulkan_abi");
        println!("cargo:rerun-if-changed=src/vulkan_abi.c");
    }
    if imgui {
        for sub in ["", "Release"] {
            println!("cargo:rustc-link-search=native={}", build.join("bindings/imgui").join(sub).display());
        }
        for lib in ["bui_cimgui", "bui_imgui"] {
            println!("cargo:rustc-link-lib=static={lib}");
        }
    }
    for lib in ["kit", "gpu", "core"] {
        for sub in ["", "Release"] {
            println!("cargo:rustc-link-search=native={}", build.join(lib).join(sub).display());
        }
    }
    for lib in ["bui_kit", "bui_gpu", "bui_core"] {
        println!("cargo:rustc-link-lib=static={lib}");
    }
    if wasi {
        // libc++ (the no-exceptions build) and the emulated parts of libc the kit was compiled against, from
        // the WASI sysroot; libc itself is Rust's own
        let sysroot = std::env::var("WASI_SYSROOT").expect("WASI_SYSROOT must name the WASI sysroot (see platform/wasm)");
        let lib = PathBuf::from(sysroot).join("lib/wasm32-wasip1");
        println!("cargo:rustc-link-search=native={}", lib.join("noeh").display());
        println!("cargo:rustc-link-search=native={}", lib.display());
        for name in ["c++", "c++abi", "wasi-emulated-signal", "wasi-emulated-process-clocks", "wasi-emulated-mman",
                     "wasi-emulated-getpid"] {
            println!("cargo:rustc-link-lib=static={name}");
        }
    } else if std::env::var("CARGO_CFG_TARGET_ENV").as_deref() != Ok("msvc") && target != "android" {
        // the C++ runtime: the kit and core carry Blender C++ sources (string search, expressions, ...),
        // and Dear ImGui with `imgui` (MSVC links its own; Android's libc++ comes with the final link,
        // platform/android)
        println!("cargo:rustc-link-lib={}", if target == "macos" { "c++" } else { "stdc++" });
    }
    if wasi {
        // nothing else to link: no window system, no threads, no dlopen
    } else if target == "windows" {
        for lib in ["user32", "gdi32", "imm32"] {
            println!("cargo:rustc-link-lib={lib}");
        }
    } else {
        // No libX11 / libGL link: the X11 window host (kit_window_x11.c) and the
        // OpenGL renderer (gpu_gl.c) dlopen() them at run time, so programs start
        // (headless) without X11 installed. dlopen itself is in libdl before glibc 2.34.
        if target == "linux" {
            println!("cargo:rustc-link-lib=dl");
        }
        if target == "macos" {
            // the Cocoa window host (kit/intern/kit_window_cocoa.m): static
            // libraries don't carry CMake's framework links to rustc
            for fw in ["Cocoa", "CoreGraphics"] {
                println!("cargo:rustc-link-lib=framework={fw}");
            }
            // video (movie_avf.m) and its sound (device_coreaudio.c). `rustc-link-lib`, not
            // `rustc-link-arg`: only a link-lib reaches the crates that depend on this one (a
            // link-arg stays with this package's own targets, and `blenderui`'s test binaries
            // then fail to link). All four frameworks ship with every macOS the kit supports
            // (11 and newer): so these link strongly here, where the C build (kit/CMakeLists.txt)
            // links them weakly (cargo has no stable weak-framework link-lib).
            if std::env::var_os("CARGO_FEATURE_VIDEO").is_some() {
                for fw in ["AVFoundation", "CoreMedia", "CoreVideo", "AudioToolbox"] {
                    println!("cargo:rustc-link-lib=framework={fw}");
                }
            }
            // HEIC through ImageIO (kit/intern/image/heic_imageio.c)
            if std::env::var_os("CARGO_FEATURE_HEIC").is_some() {
                for fw in ["ImageIO", "CoreFoundation"] {
                    println!("cargo:rustc-link-lib=framework={fw}");
                }
            }
            println!("cargo:rustc-link-lib=objc");
        }
        println!("cargo:rustc-link-lib=m");
        println!("cargo:rustc-link-lib=pthread");
    }
    for dir in ["kit", "gpu", "core", "CMakeLists.txt", "bindings/imgui", "platform/a11y/include"] {
        println!("cargo:rerun-if-changed={}", root.join(dir).display());
    }
    println!("cargo:rerun-if-env-changed=BUI_SOURCE_DIR");
    println!("cargo:rerun-if-env-changed=BUI_TEXT_STB");
    println!("cargo:include={}", root.join("kit/include").display());
    if imgui {
        println!("cargo:imgui_include={}", root.join("bindings/imgui/c").display());
    }
}
