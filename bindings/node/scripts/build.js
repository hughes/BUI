// Builds the native addon (bindings/rust/blenderui-node) and the QuickJS
// runtimes (bindings/rust/blenderui-qjs, `bui-runtime`) and copies them here
// as blenderui.<platform>-<arch>.node, bui-runtime.<platform>-<arch>[.exe]
// (the full runtime) and bui-runtime-<name>.<platform>-<arch>[.exe] for each
// smaller runtime features.json lists (`bui build` links the smallest one an
// app needs). `--debug` for a debug build; `--only full` for one runtime.
// `--vulkan` builds the Windows addon and separate source-only Vulkan runtime;
// `--only addon` builds just the addon. Default/release builds exclude Vulkan.
'use strict'
const { execFileSync } = require('node:child_process')
const fs = require('node:fs')
const path = require('node:path')
const { table } = require('../features.js')
const { TAG: tag, EXE: exe, runtimeFile } = require('../platform.js')
const rust = path.resolve(__dirname, '../../rust')
// shipped binaries: the `dist` profile (release + fat LTO, one codegen unit:
// smaller and faster; see bindings/rust/Cargo.toml)
function buildPlan (args, platform = process.platform, t = table()) {
  let only = null
  let debug = false
  let vulkan = false
  for (let i = 0; i < args.length; i++) {
    if (args[i] === '--debug') debug = true
    else if (args[i] === '--vulkan') vulkan = true
    else if (args[i] === '--only') {
      only = args[++i]
      if (!only) throw new Error('--only needs addon or a runtime name')
    } else throw new Error(`unknown build option ${args[i]}`)
  }
  if (only && only !== 'addon' && !t.runtimes.some((r) => r.name === only)) throw new Error(`unknown runtime "${only}"`)
  if (vulkan && platform !== 'win32') throw new Error('--vulkan currently requires Windows and the Vulkan SDK')
  const selected = t.runtimes.filter((r) => only ? r.name === only : vulkan ? r.features.includes('vulkan') : !r.source_only)
  if (selected.some((r) => r.source_only) && !vulkan) throw new Error('the Vulkan runtime requires --vulkan')
  if (vulkan && selected.some((r) => !r.features.includes('vulkan'))) throw new Error('--vulkan needs --only addon or --only vulkan')
  return { debug, vulkan, addon: !only || only === 'addon', runtimes: selected }
}

function main (args) {
  const plan = buildPlan(args)
  const profile = plan.debug ? [] : ['--profile', 'dist']
  const target = path.resolve(rust, process.env.CARGO_TARGET_DIR ?? 'target', plan.debug ? 'debug' : 'dist')
  const cargo = (args) => execFileSync('cargo', ['build', ...args, ...profile], { cwd: rust, stdio: 'inherit' })
  const copy = (from, to) => {
    const dest = path.join(__dirname, '..', to)
    fs.copyFileSync(path.join(target, from), dest)
    console.log(`wrote ${path.relative(process.cwd(), dest)} (${(fs.statSync(dest).size / 1048576).toFixed(2)} MB)`)
  }
  if (plan.addon) {
    // the addon alone: built with the runtimes, cargo would unify their features
    cargo(['-p', 'blenderui-node', ...(plan.vulkan ? ['--features', 'vulkan'] : [])])
    const lib = { win32: 'blenderui_node.dll', darwin: 'libblenderui_node.dylib' }[process.platform] ?? 'libblenderui_node.so'
    copy(lib, `blenderui.${tag}.node`)
  }
  for (const rt of plan.runtimes) {
    // each runtime gets only its listed kit features; source-only ones are opt-in
    const feats = ['blenderui/slug', ...rt.features.map((f) => f === 'vulkan' ? 'vulkan' : `blenderui/${f}`)]
    cargo(['-p', 'blenderui-qjs', '--no-default-features', '--features', feats.join(',')])
    copy(`bui-runtime${exe}`, runtimeFile(rt.name))
  }
}

if (require.main === module) {
  try { main(process.argv.slice(2)) } catch (e) { console.error(`bui native build: ${e.message}`); process.exitCode = 1 }
}
module.exports = { buildPlan }
