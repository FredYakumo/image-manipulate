import { app } from "electron";
import fs from "fs";
import path from "path";

interface AppSettings {
  lastImageDirectory?: string;
  snapToGrid?: boolean;
  snapToImages?: boolean;
}

function settingsPath(): string {
  return path.join(app.getPath("userData"), "settings.json");
}

function readSettings(): AppSettings {
  try {
    const value = JSON.parse(fs.readFileSync(settingsPath(), "utf8"));
    if (value && typeof value === "object" && !Array.isArray(value)) return value;
    throw new Error("Expected a settings object");
  } catch (error) {
    if ((error as NodeJS.ErrnoException).code === "ENOENT") return {};
    throw error;
  }
}

export function getSnapPreferences(): Pick<AppSettings, "snapToGrid" | "snapToImages"> {
  try {
    const { snapToGrid, snapToImages } = readSettings();
    return {
      ...(typeof snapToGrid === "boolean" && { snapToGrid }),
      ...(typeof snapToImages === "boolean" && { snapToImages })
    };
  } catch (error) {
    console.warn("Could not restore snap preferences", error);
    return {};
  }
}

export async function getLastImageDirectory(): Promise<string | undefined> {
  try {
    const directory = readSettings().lastImageDirectory;
    if (typeof directory === "string" && path.isAbsolute(directory)) {
      if ((await fs.promises.stat(directory)).isDirectory()) return directory;
    }
  } catch (error) {
    console.warn("Could not restore image directory", error);
  }
  return undefined;
}

export function updateSettings(changes: Partial<AppSettings>): void {
  try {
    const file = settingsPath();
    const settings = { ...readSettings(), ...changes };
    fs.mkdirSync(path.dirname(file), { recursive: true });
    const temporary = file + "." + process.pid + ".tmp";
    fs.writeFileSync(temporary, JSON.stringify(settings, null, 2) + "\n", { mode: 0o600 });
    fs.renameSync(temporary, file);
  } catch (error) {
    console.warn("Could not save application settings", error);
  }
}
