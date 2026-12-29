const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const test = require("node:test");
const addon = require("../native/build/Release/image_manipulate_native.node");

test("保存、另存为和导出保留 Unicode 文件名", async (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "image-save-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const source = path.join(root, "原图.png");
  fs.copyFileSync(path.join(__dirname, "../assets/icon.png"), source);
  const { item } = await addon.addImageFile(source);
  assert.equal(item.name, path.basename(source));
  await addon.saveCanvas({});
  assert.deepEqual(fs.readdirSync(root), ["原图.png"]);

  const folder = path.join(root, "中文目录");
  await addon.saveCanvas({ targetPath: path.join(folder, "另存为🖼.jpg") });
  await addon.exportCanvas({ outputPath: path.join(folder, "导出.png"), format: "png" });
  assert.deepEqual(fs.readdirSync(folder).sort(), ["另存为🖼.jpg", "导出.png"]);
});
