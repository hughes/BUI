/* Strict Vulkan validation for the existing native C test drivers.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BUI_VULKAN_RUNNER_SELF_TEST
#  include <tools/cpp/runfiles/runfiles.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <io.h>
#ifndef BUI_VULKAN_RUNNER_SELF_TEST
#  include <memory>
#  include <string>

extern "C" int bui_vulkan_test_main(void);
#endif

namespace {
FILE *capture = nullptr;
int original_stderr = -1;

/* All prefixes start with 'b', and contain no later 'b': reset to the first
 * character on a mismatch. Tracking bytes also handles a prefix split across
 * read buffers, without retaining an unbounded validation log in memory. */
bool validation_message(const char *bytes, size_t count, size_t matched[2])
{
  static const char *prefixes[] = {
      "bui gpu: Vulkan validation warning:",
      "bui gpu: Vulkan validation error:",
  };
  bool found = false;
  for (size_t i = 0; i < count; ++i) {
    for (int p = 0; p < 2; ++p) {
      if (bytes[i] == prefixes[p][matched[p]]) {
        ++matched[p];
        if (prefixes[p][matched[p]] == '\0') {
          found = true;
          matched[p] = 0;
        }
      }
      else {
        matched[p] = bytes[i] == prefixes[p][0] ? 1 : 0;
      }
    }
  }
  return found;
}

bool finish_capture()
{
  if (!capture) {
    return false;
  }
  bool failed = std::fflush(stderr) == EOF;
  FILE *output = stderr;
  if (_dup2(original_stderr, _fileno(stderr)) != 0) {
    output = stdout;
    failed = true;
  }
  failed |= _close(original_stderr) != 0;
  original_stderr = -1;
  if (std::fseek(capture, 0, SEEK_SET) != 0) {
    failed = true;
  }
  else {
    char buffer[4096];
    size_t matched[2] = {0, 0};
    while (const size_t count = std::fread(buffer, 1, sizeof(buffer), capture)) {
      failed |= validation_message(buffer, count, matched);
      failed |= std::fwrite(buffer, 1, count, output) != count;
    }
    failed |= std::ferror(capture) != 0;
  }
  failed |= std::fclose(capture) != 0;
  capture = nullptr;
  failed |= std::fflush(output) == EOF;
  if (failed) {
    std::fputs("Vulkan test failed: validation warning/error or stderr capture/replay failure\n", output);
    std::fflush(output);
  }
  return failed;
}

void finish_at_exit()
{
  /* test_gpu_api.h exits on unavailable/fallback devices. Replay that diagnostic
   * too. A successful early exit may never hide a layer or stdio failure. */
  if (capture && finish_capture()) {
    std::_Exit(EXIT_FAILURE);
  }
}

bool start_capture()
{
  if (std::fflush(stderr) == EOF) {
    return false;
  }
  capture = std::tmpfile();
  if (!capture) {
    return false;
  }
  original_stderr = _dup(_fileno(stderr));
  if (original_stderr < 0) {
    std::fclose(capture);
    capture = nullptr;
    return false;
  }
  if (_dup2(_fileno(capture), _fileno(stderr)) != 0) {
    _close(original_stderr);
    original_stderr = -1;
    std::fclose(capture);
    capture = nullptr;
    return false;
  }
  if (std::atexit(finish_at_exit) != 0) {
    finish_capture();
    return false;
  }
  return true;
}
int execute_driver(int (*driver)())
{
  if (!start_capture()) {
    std::fputs("Cannot capture Vulkan validation diagnostics\n", stderr);
    return EXIT_FAILURE;
  }
  /* Normal native drivers finish their GPU work during cleanup before returning. */
  const int result = driver();
  const bool validation_failed = finish_capture();
  return result != 0 ? result : validation_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

#ifdef BUI_VULKAN_RUNNER_SELF_TEST
int empty_driver()
{
  return 0;
}

int benign_driver()
{
  return std::fputs("bui gpu: effect:1: error: intentionally broken shader\n"
                    "bui gpu: Vulkan validation: 0 warnings, 0 errors\n", stderr) == EOF ? 2 : 0;
}

int split_prefix_driver(const char *prefix)
{
  char padding[4096];
  std::memset(padding, 'x', sizeof(padding));
  /* Put 17 bytes of the prefix before the actual replay buffer boundary. */
  if (std::fwrite(padding, 1, sizeof(padding) - 17, stderr) != sizeof(padding) - 17 ||
      std::fputs(prefix, stderr) == EOF) {
    return 2;
  }
  return 0;
}

int warning_driver()
{
  return split_prefix_driver("bui gpu: Vulkan validation warning: synthetic warning\n");
}

int error_driver()
{
  return split_prefix_driver("bui gpu: Vulkan validation error: synthetic error\n");
}

int failed_driver()
{
  return 37;
}

int failed_warning_driver()
{
  std::fputs("bui gpu: Vulkan validation warning: synthetic warning with failed driver\n", stderr);
  return 37;
}

int self_test()
{
  struct Case {
    const char *name;
    int (*driver)();
    int expected;
  };
  const Case cases[] = {
      {"empty output", empty_driver, 0},
      {"benign shader diagnostics", benign_driver, 0},
      {"warning spanning replay buffer", warning_driver, EXIT_FAILURE},
      {"error spanning replay buffer", error_driver, EXIT_FAILURE},
      {"nonzero driver status", failed_driver, 37},
      {"nonzero status with validation warning", failed_warning_driver, 37},
  };
  int failures = 0;
  for (const Case &item : cases) {
    const int actual = execute_driver(item.driver);
    if (actual != item.expected) {
      std::fprintf(stderr, "Vulkan runner self-check %s: expected %d, got %d\n",
                   item.name, item.expected, actual);
      ++failures;
    }
  }
  std::puts(failures ? "Vulkan validation runner self-check failed" :
                       "Vulkan validation runner: six CPU capture/replay/status checks passed");
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
#endif
}  // namespace

int main(int argc, char **argv)
{
#ifdef BUI_VULKAN_RUNNER_SELF_TEST
  (void)argc;
  (void)argv;
  return self_test();
#else
  if (argc != 2) {
    std::fputs("Vulkan test runner needs the validation-settings runfile key\n", stderr);
    return EXIT_FAILURE;
  }
  std::string error;
  using bazel::tools::cpp::runfiles::Runfiles;
  const std::unique_ptr<Runfiles> runfiles(Runfiles::Create(argv[0], &error));
  if (!runfiles) {
    std::fprintf(stderr, "Vulkan test runfiles: %s\n", error.c_str());
    return EXIT_FAILURE;
  }
  const std::string settings = runfiles->Rlocation(argv[1]);
  const size_t slash = settings.find_last_of("/\\");
  if (slash == std::string::npos) {
    std::fputs("Vulkan validation settings runfile was not resolved\n", stderr);
    return EXIT_FAILURE;
  }
  FILE *file = std::fopen(settings.c_str(), "rb");
  if (!file) {
    std::fprintf(stderr, "Cannot read Vulkan validation settings: %s\n", settings.c_str());
    return EXIT_FAILURE;
  }
  if (std::fclose(file) != 0 ||
      _putenv_s("VK_LAYER_SETTINGS_PATH", settings.substr(0, slash).c_str()) != 0) {
    std::fputs("Cannot configure Vulkan validation settings\n", stderr);
    return EXIT_FAILURE;
  }
  return execute_driver(bui_vulkan_test_main);
#endif
}
