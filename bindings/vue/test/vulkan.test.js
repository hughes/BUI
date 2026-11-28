// Run with the package's existing --import ./register.js loader.
// SPDX-License-Identifier: GPL-2.0-or-later
import test from 'node:test'
import smoke from '../../node/test/helpers/vulkan.js'

test('Vue: native Vulkan window and state update', { skip: !smoke.enabled, timeout: 20000 }, async (t) => {
  const [{ render }, { default: Counter }] = await Promise.all([import('../index.js'), import('./fixtures/Counter.vue')])
  await smoke.checkVulkan(t, render(Counter, { gpu: true, width: 200, height: 120 }), 'box')
})
