// SPDX-License-Identifier: GPL-2.0-or-later
'use strict'
const test = require('node:test')
const { enabled, checkVulkan } = require('../../node/test/helpers/vulkan.js')

test('React: native Vulkan window and state update', { skip: !enabled, timeout: 20000 }, async (t) => {
  const React = require('react')
  const { render } = require('..')
  function Counter () {
    const [count, setCount] = React.useState(0)
    return React.createElement('div', {
      id: 'btn', style: { width: 80, height: 30, backgroundColor: count ? '#00ff00' : '#0000ff' },
      onClick: () => setCount(count + 1),
    }, `count ${count}`)
  }
  await checkVulkan(t, render(React.createElement(Counter), { gpu: true, width: 200, height: 120 }))
})
