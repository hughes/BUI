// A shared native-window smoke for the DOM and framework adapters. Screenshots
// check retained content through the automation raster; gpuApi proves native Vulkan use.
// SPDX-License-Identifier: GPL-2.0-or-later
'use strict'
const assert = require('node:assert')
const enabled = process.env.BUI_TEST_VULKAN === '1'
const tick = () => new Promise((resolve) => setTimeout(resolve, 25))

async function checkVulkan (t, { app, window }, id = 'btn') {
  t.after(() => app.quit())
  assert.strictEqual(process.platform, 'win32', 'Vulkan currently requires Windows')
  assert.strictEqual(process.env.BUI_GPU_API, 'vulkan', 'select BUI_GPU_API=vulkan for this strict smoke')
  assert.strictEqual(app.headless, false, 'the smoke must open a native window')
  window.body.style = 'margin: 0; background: #000'
  let api = null
  const deadline = Date.now() + 10000
  while (Date.now() < deadline) {
    window.requestAnimationFrame(() => {})
    api = await window.gpuApi()
    if (api !== null) break
    await tick()
  }
  assert.strictEqual(api, 'vulkan', `native GPU startup did not select Vulkan (actual ${api ?? 'software'})`)
  const node = [...window._nodes.values()].find((n) => n.getAttribute?.('id') === id)
  assert.ok(node, 'the framework mounted its counter')
  const pixel = (s) => {
    const scale = s.width / 200
    const i = (Math.floor(20 * scale) * s.width + Math.floor(70 * scale)) * 4
    return [...s.data.subarray(i, i + 3)]
  }
  assert.deepStrictEqual(pixel(await window.screenshot()), [0, 0, 255])
  window.click(10, 10)
  const changedBy = Date.now() + 3000
  // A framework may update its text before its pending style commit reaches the UI thread.
  // Wait for the observable rendered state too, while retaining a hard failure deadline.
  let after = await window.screenshot()
  const green = (s) => pixel(s).every((v, i) => v === [0, 255, 0][i])
  while ((!node.textContent.includes('1') || !green(after)) && Date.now() < changedBy) {
    await tick()
    after = await window.screenshot()
  }
  assert.ok(node.textContent.includes('1'), 'the native click updated framework state')
  assert.deepStrictEqual(pixel(after), [0, 255, 0], 'the framework committed its updated color before the deadline')
  assert.strictEqual(await window.gpuApi(), 'vulkan', 'the native window stayed on Vulkan after the update')
}

module.exports = { enabled, checkVulkan }
