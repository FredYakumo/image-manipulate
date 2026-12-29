import { app } from "electron";
import fs from "fs";
import path from "path";

export type ImageSource = string | { type: string; bytes: ArrayBuffer };

const extensions = new Map([
  ["image/png", "png"],
  ["image/jpeg", "jpg"],
  ["image/webp", "webp"],
  ["image/tiff", "tiff"]
]);

let directory: Promise<string> | undefined;
let imageNumber = 0;
let temporaryPath: string | undefined;

export function isTemporaryImage(filePath: string): boolean {
  return temporaryPath !== undefined && path.dirname(filePath) === temporaryPath;
}

export async function resolveImageSource(source: ImageSource): Promise<string> {
  if (typeof source === "string" && path.isAbsolute(source)) return source;
  if (typeof source !== "object" || !source || !(source.bytes instanceof ArrayBuffer)) {
    throw new Error("无效的图片");
  }
  const extension = extensions.get(source.type);
  if (!extension || !source.bytes.byteLength) throw new Error("不支持的图片格式");

  directory ??= fs.promises.mkdtemp(path.join(app.getPath("temp"), "image-manipulate-"))
    .then((folder) => {
      temporaryPath = folder;
      app.once("will-quit", () => {
        try {
          fs.rmSync(folder, { recursive: true, force: true });
        } catch (error) {
          console.warn("Failed to remove temporary images", error);
        }
      });
      return folder;
    })
    .catch((error) => {
      directory = undefined;
      throw error;
    });
  const filePath = path.join(await directory, `图片-${++imageNumber}.${extension}`);
  await fs.promises.writeFile(filePath, new Uint8Array(source.bytes));
  return filePath;
}
