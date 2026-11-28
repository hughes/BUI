'use strict'
// `bui build`'s feature detection and runtime choice (features.js, features.json).
const test = require('node:test')
const assert = require('node:assert')
const { table, detect, pickRuntime, runtimePath } = require('../features.js')
const { runtimeFile } = require('../platform.js')
const fs = require('node:fs')
const os = require('node:os')
const path = require('node:path')

const names = (js) => [...detect(js).keys()].filter((n) => n !== 'freetype').sort()

test('a bundle without media needs no optional feature: the base runtime', () => {
  const js = 'jsx("div",{className:"p-4",children:jsx("button",{onClick:f,children:"Hi"})})'
  assert.deepStrictEqual(names(js), [])
  assert.strictEqual(pickRuntime(detect(js)).name, 'base')
})

test('media files in string literals and <video> are detected', () => {
  const js = 'jsx("img",{src:"logo.webp"});jsx("img",{src:`photos/a.JPG`});x("bg.png?v=2")' +
    ';jsx("video",{src:p})'
  assert.deepStrictEqual(names(js), ['jpeg', 'png', 'video', 'webp'])
  assert.strictEqual(pickRuntime(detect(js)).name, 'media')
})

test('the desktop shell is detected in the app\'s calls, not in the library\'s own code', () => {
  // the library defines `notify (` and calls `this.native.notify(`: every bundle has both
  const library = 'class App { async notify ({ title }) { return this.native.notify(String(title)) }' +
    ' async createTray () {} addRecentDocument (p) { return this.native.addRecentDocument(p) } }' +
    ' Window.prototype.setProgressBar = setProgressBar; function setProgressBar (p) {}'
  assert.deepStrictEqual(names(library), [])
  assert.strictEqual(pickRuntime(detect(library)).name, 'base')
  for (const call of ['app.createTray({})', 'await app.notify({ title: "x" })', 'win.setProgressBar(0.5)', 'app.addRecentDocument(p)']) {
    assert.deepStrictEqual(names(library + ';' + call), ['shell'], call)
    assert.strictEqual(pickRuntime(detect(library + ';' + call)).name, 'full', call)
  }
})

test('the GPU and the file browser need the full runtime', () => {
  assert.strictEqual(pickRuntime(new Set(['gpu'])).name, 'full') // explicit: a gpu option is in every bundle's library code
  assert.strictEqual(pickRuntime(new Set(['filebrowser'])).name, 'full')
})

test('explicit features are checked against the table', () => {
  assert.throws(() => pickRuntime(new Set(['jpeg2000'])), /unknown feature "jpeg2000"/)
  assert.strictEqual(pickRuntime(new Set(['png', 'video'])).name, 'media')
  assert.strictEqual(pickRuntime(new Set(['avif', 'heic'])).name, 'media')
})

test('Vulkan is explicit and source-only; the default full runtime stays unchanged', () => {
  const t = table()
  const full = t.runtimes.find((r) => r.name === 'full')
  const vk = pickRuntime(new Set(['vulkan']))
  assert.strictEqual(vk.name, 'vulkan')
  assert.strictEqual(vk.source_only, true)
  assert.deepStrictEqual([...vk.features].sort(), [...full.features, 'vulkan'].sort())
  assert.strictEqual(full.features.includes('vulkan'), false)
  assert.strictEqual(pickRuntime(new Set(['gpu'])).name, 'full')
  assert.strictEqual(detect('BUI_GPU_API="vulkan"; app.gpuApi()').has('vulkan'), false)
})

test('a source-only runtime never falls back to a default or packaged runtime', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'bui-runtime-choice-'))
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }))
  const localDir = path.join(dir, 'local')
  const packageDir = path.join(dir, 'package')
  fs.mkdirSync(localDir)
  fs.mkdirSync(packageDir)
  fs.writeFileSync(path.join(localDir, runtimeFile('full')), 'ordinary full runtime')
  fs.writeFileSync(path.join(packageDir, runtimeFile('vulkan')), 'not a local source build')
  const options = { localDir, packageDir, workspaceDir: path.join(dir, 'target') }
  assert.strictEqual(runtimePath('base', options), path.join(localDir, runtimeFile('full')))
  assert.throws(() => runtimePath('vulkan', options), /source-only.*not built locally/)
  const vk = path.join(localDir, runtimeFile('vulkan'))
  fs.writeFileSync(vk, 'explicitly built source runtime')
  assert.strictEqual(runtimePath('vulkan', options), vk)
})
