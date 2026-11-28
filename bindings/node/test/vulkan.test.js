// Explicit hardware smoke: BUI_TEST_VULKAN=1 BUI_GPU=1 BUI_GPU_API=vulkan.
// SPDX-License-Identifier: GPL-2.0-or-later
'use strict'
const test = require('node:test')
const { enabled, checkVulkan } = require('./helpers/vulkan.js')

test('native DOM: Vulkan window and state update', { skip: !enabled, timeout: 20000 }, async (t) => {
  const { App } = require('..')
  const app = new App({ gpu: true })
  const window = app.window({ width: 200, height: 120, gpu: true })
  const button = window.createElement('div')
  button.setAttribute('id', 'btn')
  button.style = { width: 80, height: 30, backgroundColor: '#0000ff' }
  button.textContent = 'count 0'
  button.addEventListener('click', () => {
    button.textContent = 'count 1'
    button.style = { width: 80, height: 30, backgroundColor: '#00ff00' }
  })
  window.body.appendChild(button)
  await checkVulkan(t, { app, window })
})
