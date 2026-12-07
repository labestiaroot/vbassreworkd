import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const workspaceRoot = path.resolve(__dirname, '..', '..');
const halRoot = __dirname;
const includeDir = path.join(halRoot, 'include');
const buildRoot = path.join(workspaceRoot, 'build', 'hal');

function resolveZigExecutable() {
  if (process.env.ZIG_EXE && fs.existsSync(process.env.ZIG_EXE)) {
    return process.env.ZIG_EXE;
  }

  const pathDirs = (process.env.PATH || '').split(path.delimiter).filter(Boolean);
  for (const dir of pathDirs) {
    const candidate = path.join(dir, process.platform === 'win32' ? 'zig.exe' : 'zig');
    if (fs.existsSync(candidate)) {
      return candidate;
    }
  }

  if (process.env.LOCALAPPDATA) {
    const wingetCandidate = path.join(
      process.env.LOCALAPPDATA,
      'Microsoft',
      'WinGet',
      'Packages',
      'zig.zig_Microsoft.Winget.Source_8wekyb3d8bbwe',
      'zig-x86_64-windows-0.17.1',
      'zig.exe'
    );
    if (fs.existsSync(wingetCandidate)) {
      return wingetCandidate;
    }
  }

  throw new Error('Unable to locate zig executable in PATH or WinGet package folder.');
}

function listCSources(dirPath) {
  return fs
    .readdirSync(dirPath, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith('.c'))
    .map((entry) => path.join(dirPath, entry.name))
    .sort();
}

function validateJsonContracts() {
  const contractPath = path.join(halRoot, 'hal-contract.json');
  const catalogPath = path.join(halRoot, 'hal-symbols-catalog.json');
  const contract = JSON.parse(fs.readFileSync(contractPath, 'utf8'));
  const catalog = JSON.parse(fs.readFileSync(catalogPath, 'utf8'));
  if (contract.library !== 'volca_bass_hal' || catalog.library !== 'volca_bass_hal') {
    throw new Error('HAL JSON metadata mismatch.');
  }
}

function buildTarget({ zigExe, name, archiveName, sources, cflags }) {
  const targetDir = path.join(buildRoot, name);
  const objDir = path.join(targetDir, 'obj');
  fs.mkdirSync(objDir, { recursive: true });

  const objects = [];
  for (const srcFile of sources) {
    const baseName = path.basename(srcFile, '.c');
    const objFile = path.join(objDir, `${baseName}.o`);
    const args = ['cc', ...cflags, `-I${includeDir}`, '-c', srcFile, '-o', objFile];
    execFileSync(zigExe, args, { stdio: 'inherit' });
    objects.push(objFile);
  }

  const archivePath = path.join(targetDir, archiveName);
  if (fs.existsSync(archivePath)) {
    fs.unlinkSync(archivePath);
  }
  execFileSync(zigExe, ['ar', 'rcs', archivePath, ...objects], { stdio: 'inherit' });

  const stat = fs.statSync(archivePath);
  if (stat.size <= 0) {
    throw new Error(`Archive ${archivePath} is empty.`);
  }
  return { archivePath, sizeBytes: stat.size, objectCount: objects.length };
}

function main() {
  const zigExe = resolveZigExecutable();
  validateJsonContracts();

  const commonSources = listCSources(path.join(halRoot, 'src', 'common'));
  const hostSources = [...commonSources, ...listCSources(path.join(halRoot, 'src', 'host'))];
  const tmpmSources = [...commonSources, ...listCSources(path.join(halRoot, 'src', 'tmpm330'))];

  const hostResult = buildTarget({
    zigExe,
    name: 'host',
    archiveName: 'libvolca_bass_hal_host.a',
    sources: hostSources,
    cflags: ['-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla', '-O2']
  });

  const tmpmResult = buildTarget({
    zigExe,
    name: 'tmpm330',
    archiveName: 'libvolca_bass_hal_tmpm330.a',
    sources: tmpmSources,
    cflags: [
      '-target',
      'thumb-freestanding-eabi',
      '-mcpu=cortex_m3',
      '-std=c11',
      '-Oz',
      '-flto',
      '-ffreestanding',
      '-fno-builtin',
      '-fno-exceptions',
      '-fdata-sections',
      '-ffunction-sections',
      '-Wall',
      '-Wextra',
      '-Werror',
      '-pedantic',
      '-Wvla'
    ]
  });

  console.log(
    JSON.stringify(
      {
        ok: true,
        zigVersion: execFileSync(zigExe, ['version'], { encoding: 'utf8' }).trim(),
        host: {
          archive: path.relative(workspaceRoot, hostResult.archivePath).replace(/\\/g, '/'),
          sizeBytes: hostResult.sizeBytes,
          objects: hostResult.objectCount
        },
        tmpm330: {
          archive: path.relative(workspaceRoot, tmpmResult.archivePath).replace(/\\/g, '/'),
          sizeBytes: tmpmResult.sizeBytes,
          objects: tmpmResult.objectCount
        }
      },
      null,
      2
    )
  );
}

main();
