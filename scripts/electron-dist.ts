import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import {
    existsSync,
    mkdirSync,
    readFileSync,
    readdirSync,
    realpathSync,
    renameSync,
    rmSync,
    symlinkSync,
    writeFileSync,
} from 'node:fs';
import { createRequire } from 'node:module';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

interface ElectronPackage {
    version: string;
}

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const electronDir = path.join(root, 'node_modules', 'electron');
const electronPackageFile = path.join(electronDir, 'package.json');
if (!existsSync(electronPackageFile)) throw new Error('未安装 electron，请先运行 pnpm install');

const electronPackage = JSON.parse(readFileSync(electronPackageFile, 'utf8')) as ElectronPackage;
const version = electronPackage.version;
const platform = process.env.ELECTRON_INSTALL_PLATFORM ?? process.platform;
const arch = process.env.ELECTRON_INSTALL_ARCH ?? process.arch;
const zipName = `electron-v${version}-${platform}-${arch}.zip`;
const platformPath =
    platform === 'darwin' || platform === 'mas'
        ? 'Electron.app/Contents/MacOS/Electron'
        : platform === 'win32'
          ? 'electron.exe'
          : 'electron';
const proxy = process.env.ELECTRON_PROXY ?? 'http://127.0.0.1:7897';

function defaultSharedRoot(): string {
    if (process.env.ELECTRON_DIST_CACHE) return process.env.ELECTRON_DIST_CACHE;
    if (process.platform === 'darwin') return path.join(os.homedir(), 'Library', 'Caches', 'electron-dist');
    if (process.platform === 'win32') {
        return path.join(process.env.LOCALAPPDATA ?? path.join(os.homedir(), 'AppData', 'Local'), 'electron-dist');
    }
    return path.join(process.env.XDG_CACHE_HOME ?? path.join(os.homedir(), '.cache'), 'electron-dist');
}

function electronZipCacheRoots(): string[] {
    const roots = new Set<string>();
    if (process.env.electron_config_cache) roots.add(process.env.electron_config_cache);
    if (process.env.ELECTRON_CACHE) roots.add(process.env.ELECTRON_CACHE);
    if (process.platform === 'darwin') roots.add(path.join(os.homedir(), 'Library', 'Caches', 'electron'));
    else if (process.platform === 'win32') {
        roots.add(path.join(process.env.LOCALAPPDATA ?? path.join(os.homedir(), 'AppData', 'Local'), 'electron', 'Cache'));
    } else {
        roots.add(path.join(process.env.XDG_CACHE_HOME ?? path.join(os.homedir(), '.cache'), 'electron'));
    }
    return [...roots];
}

function findFile(dir: string, name: string): string | null {
    if (!existsSync(dir)) return null;
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
        const fullPath = path.join(dir, entry.name);
        if (entry.isFile() && entry.name === name) return fullPath;
        if (entry.isDirectory()) {
            const nested = findFile(fullPath, name);
            if (nested) return nested;
        }
    }
    return null;
}

function sha256(file: string): string {
    return createHash('sha256').update(readFileSync(file)).digest('hex');
}

function expectedChecksum(): string {
    const checksums = JSON.parse(readFileSync(path.join(electronDir, 'checksums.json'), 'utf8')) as Record<string, string>;
    const checksum = checksums[zipName];
    if (!checksum) throw new Error(`找不到 ${zipName} 的校验和`);
    return checksum;
}

function downloadZip(target: string): void {
    const mirror = (process.env.ELECTRON_MIRROR ?? 'https://github.com/electron/electron/releases/download').replace(/\/+$/, '');
    const url = `${mirror}/v${version}/${zipName}`;
    const args = ['-fL', '--retry', '3', '--connect-timeout', '15', '-o', target];
    if (proxy) args.push('-x', proxy);
    args.push(url);
    process.stdout.write(`下载 Electron ${version}（代理 ${proxy}）：${url}\n`);
    const result = spawnSync('curl', args, { stdio: 'inherit' });
    if (result.error || result.status !== 0) throw new Error(`Electron 下载失败：${url}`);
}

function isReady(dir: string): boolean {
    try {
        const installedVersion = readFileSync(path.join(dir, 'version'), 'utf8').trim().replace(/^v/, '');
        return installedVersion === version && existsSync(path.join(dir, platformPath));
    } catch {
        return false;
    }
}

async function extractZip(zipFile: string, dir: string): Promise<void> {
    const require = createRequire(path.join(installedElectronDir, 'package.json'));
    const extractorPath = require.resolve('@electron-internal/extract-zip');
    const extractor = (await import(pathToFileURL(extractorPath).href)) as {
        extract: (source: string, options: { dir: string }) => Promise<void>;
    };
    await extractor.extract(zipFile, { dir });
}

const installedElectronDir = realpathSync(electronDir);
const sharedRoot = defaultSharedRoot();
const sharedDir = path.join(sharedRoot, `v${version}-${platform}-${arch}`);

if (!isReady(sharedDir)) {
    mkdirSync(sharedRoot, { recursive: true });
    const stagingDir = path.join(sharedRoot, `.tmp-${process.pid}-${Date.now()}`);
    const downloadedZip = path.join(sharedRoot, `.download-${process.pid}-${Date.now()}-${zipName}`);
    mkdirSync(stagingDir, { recursive: true });
    try {
        const checksum = expectedChecksum();
        let zipFile: string | null = null;
        for (const cacheRoot of electronZipCacheRoots()) {
            const candidate = findFile(cacheRoot, zipName);
            if (candidate && sha256(candidate) === checksum) {
                zipFile = candidate;
                break;
            }
        }
        if (!zipFile) {
            downloadZip(downloadedZip);
            if (sha256(downloadedZip) !== checksum) throw new Error(`${zipName} 校验和不匹配`);
            zipFile = downloadedZip;
        }
        await extractZip(zipFile, stagingDir);
        if (!isReady(stagingDir)) throw new Error(`Electron ${version} 解压结果不完整：${stagingDir}`);
        rmSync(sharedDir, { recursive: true, force: true });
        renameSync(stagingDir, sharedDir);
        process.stdout.write(`Electron 共享目录已准备：${sharedDir}\n`);
    } finally {
        rmSync(stagingDir, { recursive: true, force: true });
        rmSync(downloadedZip, { force: true });
    }
}

const distLink = path.join(installedElectronDir, 'dist');
if (!existsSync(distLink) || realpathSync(distLink) !== realpathSync(sharedDir)) {
    rmSync(distLink, { recursive: true, force: true });
    symlinkSync(sharedDir, distLink, process.platform === 'win32' ? 'junction' : 'dir');
}
writeFileSync(path.join(installedElectronDir, 'path.txt'), platformPath);
