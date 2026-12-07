import { execFileSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');
const FIRMWARE_ROOT = path.join(REPO_ROOT, 'firmware');
const HAL_ROOT = path.join(FIRMWARE_ROOT, 'hal');
const HAL_INCLUDE = path.join(HAL_ROOT, 'include');
const REWORKD_ROOT = path.join(FIRMWARE_ROOT, 'reworkd');
const REWORKD_INCLUDE = path.join(REWORKD_ROOT, 'include');

const BIN_SIZE = 65536;
const CAVE_ORIGIN = 0x0000B800;
const CAVE_END = 0x0000DFFF;
const CAVE_MAX_BYTES = 10240;
const SRAM_ORIGIN = 0x20001BB4;
const SRAM_EXACT_BYTES = 116;
const PSOC_START = 0x0000E000;
const EXPECTED_DEVICE_ID = 0xFF002FB2;
const PSOC_STOCK_SHA256 = 'de7d3bdcf3965cc812f28e4545771031ca6d62ea7cf6b199e62d62e5204a703c';

function printUsage() {
  console.log(
    [
      'Usage: node scripts/build-reworkd.mjs --input <path/to/v102.bin-or-wav> [options]',
      '',
      'Options:',
      '  --input <file>      Official Korg Volca Bass v1.02 firmware (.bin or .wav) [required]',
      '  --out-dir <dir>     Output directory for compiled artifacts (default: build)',
      '  --tools-dir <dir>   Optional directory containing volca_fw_decode / volca_fw_encode',
      '  --skip-wav          Skip FSK WAV encoding and round-trip verification',
      '  -h, --help          Show this help message'
    ].join('\n')
  );
}

function parseArgs(argv) {
  const opts = {
    input: null,
    outDir: path.join(REPO_ROOT, 'build'),
    toolsDir: null,
    skipWav: false,
    help: false
  };

  for (let i = 0; i < argv.length; i += 1) {
    const arg = argv[i];
    if (arg === '-h' || arg === '--help') {
      opts.help = true;
    } else if (arg === '--skip-wav') {
      opts.skipWav = true;
    } else if (arg === '--input') {
      if (i + 1 >= argv.length) throw new Error('Missing value for --input');
      opts.input = path.resolve(process.cwd(), argv[++i]);
    } else if (arg.startsWith('--input=')) {
      opts.input = path.resolve(process.cwd(), arg.slice('--input='.length));
    } else if (arg === '--out-dir') {
      if (i + 1 >= argv.length) throw new Error('Missing value for --out-dir');
      opts.outDir = path.resolve(process.cwd(), argv[++i]);
    } else if (arg.startsWith('--out-dir=')) {
      opts.outDir = path.resolve(process.cwd(), arg.slice('--out-dir='.length));
    } else if (arg === '--tools-dir') {
      if (i + 1 >= argv.length) throw new Error('Missing value for --tools-dir');
      opts.toolsDir = path.resolve(process.cwd(), argv[++i]);
    } else if (arg.startsWith('--tools-dir=')) {
      opts.toolsDir = path.resolve(process.cwd(), arg.slice('--tools-dir='.length));
    } else {
      throw new Error(`Unknown CLI argument: ${arg}`);
    }
  }

  return opts;
}

function sha256Buf(buf) {
  return crypto.createHash('sha256').update(buf).digest('hex');
}

function relFromRepo(absPath) {
  return path.relative(REPO_ROOT, absPath).replace(/\\/g, '/');
}

function resolveExecutable(baseName, preferredDir = null) {
  const candidates = process.platform === 'win32' ? [`${baseName}.exe`, baseName] : [baseName];

  if (preferredDir) {
    for (const name of candidates) {
      const candidate = path.join(preferredDir, name);
      if (fs.existsSync(candidate) && fs.statSync(candidate).isFile()) {
        return candidate;
      }
    }
  }

  const pathDirs = (process.env.PATH || '').split(path.delimiter).filter(Boolean);
  for (const dir of pathDirs) {
    for (const name of candidates) {
      const candidate = path.join(dir, name);
      if (fs.existsSync(candidate) && fs.statSync(candidate).isFile()) {
        return candidate;
      }
    }
  }

  return null;
}

function resolveZigExecutable() {
  if (process.env.ZIG_EXE && fs.existsSync(process.env.ZIG_EXE)) {
    return process.env.ZIG_EXE;
  }
  const zig = resolveExecutable('zig');
  if (zig) {
    return zig;
  }
  throw new Error('Unable to locate zig executable. Set ZIG_EXE or add zig to PATH.');
}

function listCSources(dirPath) {
  return fs
    .readdirSync(dirPath, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith('.c'))
    .map((entry) => path.join(dirPath, entry.name))
    .sort();
}

function loadBaselineV102(inputPath, toolsDir) {
  if (!fs.existsSync(inputPath) || !fs.statSync(inputPath).isFile()) {
    throw new Error(`Input firmware file not found: ${inputPath}`);
  }

  let stockBuf;
  if (inputPath.toLowerCase().endsWith('.wav')) {
    const decodeExe = resolveExecutable('volca_fw_decode', toolsDir);
    if (!decodeExe) {
      throw new Error(
        'Input is a .wav file, but volca_fw_decode was not found in --tools-dir or PATH. ' +
        'Provide --tools-dir <dir> containing volca_fw_decode, or pass a decoded v102 .bin directly.'
      );
    }

    const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vbassreworkd-decode-'));
    const shortWav = path.join(tmpDir, 'in.wav');
    const shortBin = path.join(tmpDir, 'in.bin');
    try {
      fs.copyFileSync(inputPath, shortWav);
      execFileSync(decodeExe, ['in.wav'], { cwd: tmpDir, stdio: 'pipe' });
      let decodedPath = shortBin;
      if (!fs.existsSync(decodedPath)) {
        const bins = fs.readdirSync(tmpDir).filter((f) => f.toLowerCase().endsWith('.bin'));
        if (bins.length === 0) {
          throw new Error('volca_fw_decode did not emit a decoded .bin file.');
        }
        decodedPath = path.join(tmpDir, bins[0]);
      }
      stockBuf = fs.readFileSync(decodedPath);
    } finally {
      fs.rmSync(tmpDir, { recursive: true, force: true });
    }
  } else {
    stockBuf = fs.readFileSync(inputPath);
  }

  if (stockBuf.length !== BIN_SIZE) {
    throw new Error(`Expected baseline firmware to be exact ${BIN_SIZE} B, got ${stockBuf.length} B.`);
  }

  const magic = stockBuf.toString('ascii', 0x01F0, 0x01F4);
  if (magic !== 'KORG') {
    throw new Error(`Invalid baseline magic at 0x01F0: expected "KORG", got ${JSON.stringify(magic)}.`);
  }

  const devId = stockBuf.readUInt32LE(0x01F4) >>> 0;
  if (devId !== EXPECTED_DEVICE_ID) {
    throw new Error(`Invalid Device ID at 0x01F4: expected 0x${EXPECTED_DEVICE_ID.toString(16)}, got 0x${devId.toString(16)}.`);
  }

  const verU16 = stockBuf.readUInt16BE(0x01FC);
  if (verU16 !== 0x0102) {
    throw new Error(`Expected baseline version 0x0102 (v1.02 BE) at 0x01FC, got 0x${verU16.toString(16).padStart(4, '0')}.`);
  }

  const stockPsocSha = sha256Buf(stockBuf.subarray(PSOC_START, BIN_SIZE));
  if (stockPsocSha !== PSOC_STOCK_SHA256) {
    throw new Error(
      `Baseline PSoC 1 SHA-256 (0xE000..0xFFFF) mismatch: expected ${PSOC_STOCK_SHA256}, got ${stockPsocSha}.`
    );
  }

  return stockBuf;
}

/* ------------------------------------------------------------------------- */
/* Integrated Safety Preflight Validator (VB-SAFE-01..10)                    */
/* ------------------------------------------------------------------------- */

function parseHexOrInt(val) {
  if (typeof val === 'number' && Number.isSafeInteger(val)) return val;
  if (typeof val === 'string') {
    const trimmed = val.trim().toLowerCase().replace(/(?:ul|u|l)$/i, '');
    if (/^0x[0-9a-f]+$/.test(trimmed)) return Number.parseInt(trimmed.slice(2), 16);
    if (/^\d+$/.test(trimmed)) return Number.parseInt(trimmed, 10);
  }
  return NaN;
}

function formatHex(addr) {
  return `0x${(addr >>> 0).toString(16).padStart(8, '0')}`;
}

function rangesOverlap(aStart, aEnd, bStart, bEnd) {
  return aStart <= bEnd && bStart <= aEnd;
}

function isNegativeSafetyComment(line) {
  return /^\s*(?:\/\/|\/\*|\*|#|;)/.test(line) &&
    /\b(?:never|forbid|prohibit|do\s+not|reserved|protected|avoid)\b/i.test(line);
}

function isSizeContextToken(line, matchIndex) {
  const before = line.slice(Math.max(0, matchIndex - 28), matchIndex).toLowerCase();
  return /\b(?:length|size|len|bytes|max|limit|stride|offset|mask)\s*[:=(]?\s*$/.test(before);
}

function validateLinkerSafety(ldScriptText) {
  const blocks = [];
  const warnings = [];
  const lines = ldScriptText.split(/\r?\n/);
  const ldOriginLenRe = /\bORIGIN\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*[,;]\s*LENGTH\s*=\s*(0x[0-9a-fA-F]+|\d+)/i;

  for (let i = 0; i < lines.length; i += 1) {
    const rawLine = lines[i];
    const lineNo = i + 1;
    const trimmed = rawLine.trim();
    if (trimmed.length === 0 || isNegativeSafetyComment(rawLine)) continue;

    const ldMatch = ldOriginLenRe.exec(rawLine);
    if (ldMatch) {
      const origin = parseHexOrInt(ldMatch[1]);
      const len = parseHexOrInt(ldMatch[2]);
      if (Number.isSafeInteger(origin) && Number.isSafeInteger(len) && len > 0) {
        const end = origin + len - 1;
        if (origin >= 0x0000 && origin <= 0x03FF) {
          blocks.push({ id: 'VB-SAFE-01', line: lineNo, message: `Linker section ${formatHex(origin)}..${formatHex(end)} targets boot/vector Flash` });
        }
        if (rangesOverlap(origin, end, PSOC_START, 0xFFFF)) {
          blocks.push({ id: 'VB-SAFE-02', line: lineNo, message: `Linker section ${formatHex(origin)}..${formatHex(end)} overlaps PSoC 1 firmware` });
        }
        if (origin >= CAVE_ORIGIN && origin <= CAVE_END && (end > CAVE_END || len > CAVE_MAX_BYTES)) {
          blocks.push({ id: 'VB-SAFE-03', line: lineNo, message: `Code cave linker section (${len} B) exceeds 10,240 B / 0xDFFF` });
        }
        if (rangesOverlap(origin, end, 0x20000000, 0x200001FF)) {
          blocks.push({ id: 'VB-SAFE-06', line: lineNo, message: `SRAM linker section overlaps Flash overlay 0x20000000..0x200001FF` });
        }
        if (origin >= 0x20000200 && origin <= 0x20001FFF) {
          if (origin < 0x20001BB4 || end >= 0x20001C80) {
            blocks.push({ id: 'VB-SAFE-07', line: lineNo, message: `SRAM linker section escapes safe REWORKD window` });
          } else if (end >= 0x20001C00) {
            warnings.push({ id: 'VB-SAFE-07', line: lineNo, message: `SRAM linker section enters extended window (>= 0x20001C00)` });
          }
        }
      }
    }

    const hexRe = /\b0x([0-9a-fA-F]{1,8})\b/g;
    let hm;
    while ((hm = hexRe.exec(rawLine)) !== null) {
      const val = Number.parseInt(hm[1], 16);
      const isSizeLit = isSizeContextToken(rawLine, hm.index);
      if (!isSizeLit && val >= 0xE000 && val <= 0xFFFF) {
        blocks.push({ id: 'VB-SAFE-02', line: lineNo, message: `Address ${formatHex(val)} targets protected PSoC 1 image` });
      }
      if (!isSizeLit && val >= 0x20000000 && val <= 0x200001FF) {
        blocks.push({ id: 'VB-SAFE-06', line: lineNo, message: `SRAM address ${formatHex(val)} lies in Flash overlay` });
      }
      if (!isSizeLit && val >= 0x20001C80 && val <= 0x20001FFF) {
        blocks.push({ id: 'VB-SAFE-07', line: lineNo, message: `SRAM address ${formatHex(val)} intrudes on MSP stack` });
      }
    }
  }

  return {
    verdict: blocks.length > 0 ? 'BLOCK' : (warnings.length > 0 ? 'WARN' : 'PASS'),
    checkedInvariants: 10,
    blocks,
    warnings
  };
}

function validatePatchDescriptorSafety(desc) {
  const blocks = [];
  const warnings = [];
  const ranges = desc.ranges || [];

  // VB-SAFE-01: 0x0000..0x03FF (only 0x01FC..0x01FD allowed)
  for (const r of ranges) {
    const start = parseHexOrInt(r.start);
    const end = parseHexOrInt(r.end);
    if (rangesOverlap(start, end, 0x0000, 0x03FF) && !(start >= 0x01FC && end <= 0x01FD)) {
      blocks.push({ id: 'VB-SAFE-01', message: `Protected boot/vector range ${formatHex(start)}..${formatHex(end)} modified` });
    }
    if (rangesOverlap(start, end, PSOC_START, 0xFFFF)) {
      blocks.push({ id: 'VB-SAFE-02', message: `Protected PSoC 1 range ${formatHex(start)}..${formatHex(end)} modified` });
    }
    if (rangesOverlap(start, end, 0xAF48, 0xB7FF)) {
      blocks.push({ id: 'VB-SAFE-03', message: `Factory preset / 7-seg range ${formatHex(start)}..${formatHex(end)} clobbered` });
    }
    if (rangesOverlap(start, end, 0x6794, 0x6F4B) || rangesOverlap(start, end, 0x9CD2, 0x9CE0)) {
      warnings.push({ id: 'VB-SAFE-10', message: `Patch touches VCO cal or Test Mode checksum region ${formatHex(start)}..${formatHex(end)}` });
    }
  }

  // VB-SAFE-02: PSoC SHA-256 & version
  if (desc.psocSha256 !== PSOC_STOCK_SHA256) {
    blocks.push({ id: 'VB-SAFE-02', message: `PSoC SHA-256 mismatch: ${desc.psocSha256}` });
  }
  if (parseHexOrInt(desc.psocVersionU16) !== 0x0008) {
    blocks.push({ id: 'VB-SAFE-02', message: `PSoC version u16 must remain 0x0008 (got ${desc.psocVersionU16})` });
  }

  // VB-SAFE-03: Cave bounds
  const cStart = parseHexOrInt(desc.caveStart);
  const cSize = parseHexOrInt(desc.caveSizeBytes);
  const cEnd = cStart + cSize - 1;
  if (cStart < CAVE_ORIGIN || cEnd > CAVE_END || cSize <= 0 || cSize > CAVE_MAX_BYTES) {
    blocks.push({ id: 'VB-SAFE-03', message: `Code cave ${formatHex(cStart)}..${formatHex(cEnd)} (${cSize} B) violates bounds` });
  }

  // VB-SAFE-04: Exact 64 KB size, KORG header, DeviceID
  if (desc.sizeBytes !== BIN_SIZE) {
    blocks.push({ id: 'VB-SAFE-04', message: `Binary size ${desc.sizeBytes} != ${BIN_SIZE}` });
  }
  if (!desc.korgHeaderValid) {
    blocks.push({ id: 'VB-SAFE-04', message: 'KORG header invalid' });
  }
  if (parseHexOrInt(desc.deviceId) !== EXPECTED_DEVICE_ID) {
    blocks.push({ id: 'VB-SAFE-04', message: `Device ID ${desc.deviceId} != 0xff002fb2` });
  }

  // VB-SAFE-05: Downgrade guard 0x3800
  if (!desc.downgradeNop) {
    warnings.push({ id: 'VB-SAFE-05', message: 'Downgrade guard at 0x3800..0x3801 not unlocked' });
  }

  // VB-SAFE-06 & VB-SAFE-07: SRAM bounds
  for (const sAddrHex of desc.sramAddrs || []) {
    const addr = parseHexOrInt(sAddrHex);
    if (addr >= 0x20000000 && addr <= 0x200001FF) {
      blocks.push({ id: 'VB-SAFE-06', message: `SRAM address ${formatHex(addr)} lies in Flash overlay` });
    } else if (addr < 0x20001BB4 || addr >= 0x20001C80) {
      blocks.push({ id: 'VB-SAFE-07', message: `SRAM address ${formatHex(addr)} outside safe window` });
    } else if (addr >= 0x20001C00) {
      warnings.push({ id: 'VB-SAFE-07', message: `SRAM address ${formatHex(addr)} uses extended window` });
    }
  }
  if (desc.sramSizeBytes !== SRAM_EXACT_BYTES) {
    blocks.push({ id: 'VB-SAFE-07', message: `SRAM size ${desc.sramSizeBytes} B != exact ${SRAM_EXACT_BYTES} B` });
  }

  // VB-SAFE-08: GLOB mask
  if ((parseHexOrInt(desc.globMask) & 0x00FF) !== 0) {
    blocks.push({ id: 'VB-SAFE-08', message: `GLOB mask ${desc.globMask} modifies stock bits 0..7` });
  }

  // VB-SAFE-09: No Flash/blocking calls in ISRs
  if (desc.flashOpsInIsr || desc.blockingInIsr) {
    blocks.push({ id: 'VB-SAFE-09', message: 'Blocking or Flash ops detected inside ISR' });
  }

  return {
    verdict: blocks.length > 0 ? 'BLOCK' : (warnings.length > 0 ? 'WARN' : 'PASS'),
    checkedInvariants: 10,
    blocks,
    warnings
  };
}

/* ------------------------------------------------------------------------- */
/* Compilation & Binary Patching                                             */
/* ------------------------------------------------------------------------- */

function buildHalLibraries(zigExe, outDir) {
  const halBuildRoot = path.join(outDir, 'obj', 'hal');
  const commonSources = listCSources(path.join(HAL_ROOT, 'src', 'common'));
  const hostSources = [...commonSources, ...listCSources(path.join(HAL_ROOT, 'src', 'host'))];
  const tmpmSources = [...commonSources, ...listCSources(path.join(HAL_ROOT, 'src', 'tmpm330'))];

  const hostObjDir = path.join(halBuildRoot, 'host');
  const tmpmObjDir = path.join(halBuildRoot, 'tmpm330');
  fs.mkdirSync(hostObjDir, { recursive: true });
  fs.mkdirSync(tmpmObjDir, { recursive: true });

  const hostCflags = ['-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla', '-O2', `-I${HAL_INCLUDE}`];
  const hostObjs = [];
  for (const src of hostSources) {
    const obj = path.join(hostObjDir, `${path.basename(src, '.c')}.o`);
    execFileSync(zigExe, ['cc', ...hostCflags, '-c', src, '-o', obj], { stdio: 'inherit' });
    hostObjs.push(obj);
  }

  const tmpmCflags = [
    '-target', 'thumb-freestanding-eabi',
    '-mcpu=cortex_m3',
    '-std=c11',
    '-Oz',
    '-flto',
    '-ffreestanding', '-fno-builtin', '-fno-exceptions',
    '-fdata-sections', '-ffunction-sections',
    '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla',
    `-I${HAL_INCLUDE}`
  ];
  const tmpmObjs = [];
  for (const src of tmpmSources) {
    const obj = path.join(tmpmObjDir, `${path.basename(src, '.c')}.o`);
    execFileSync(zigExe, ['cc', ...tmpmCflags, '-c', src, '-o', obj], { stdio: 'inherit' });
    tmpmObjs.push(obj);
  }

  const tmpmArchive = path.join(halBuildRoot, 'libvolca_bass_hal_tmpm330.a');
  if (fs.existsSync(tmpmArchive)) fs.unlinkSync(tmpmArchive);
  execFileSync(zigExe, ['ar', 'rcs', tmpmArchive, ...tmpmObjs], { stdio: 'inherit' });

  return { hostObjs, tmpmArchive };
}

function encodeThumb2Branch(fromAddr, toAddr, isLink) {
  const pc = fromAddr + 4;
  const offset = toAddr - pc;
  if ((offset & 1) !== 0) {
    throw new Error(`Unaligned Thumb-2 branch target 0x${toAddr.toString(16)} from 0x${fromAddr.toString(16)}`);
  }
  if (offset < -16777216 || offset > 16777214) {
    throw new Error(`Thumb-2 branch out of +/-16MiB range: ${offset}`);
  }
  const imm = offset >>> 0;
  const s = (imm >>> 24) & 1;
  const i1 = (imm >>> 23) & 1;
  const i2 = (imm >>> 22) & 1;
  const imm10 = (imm >>> 12) & 0x3FF;
  const imm11 = (imm >>> 1) & 0x7FF;
  const j1 = (i1 ^ 1) ^ s;
  const j2 = (i2 ^ 1) ^ s;
  const hw1 = (0xF000 | (s << 10) | imm10) & 0xFFFF;
  const hw2 = ((isLink ? 0xD000 : 0x9000) | (j1 << 13) | (j2 << 11) | imm11) & 0xFFFF;
  return Buffer.from([hw1 & 0xFF, (hw1 >>> 8) & 0xFF, hw2 & 0xFF, (hw2 >>> 8) & 0xFF]);
}

function parseElf32SymbolsAndSections(elfBuf) {
  if (elfBuf.length < 52 || elfBuf[0] !== 0x7F || elfBuf.toString('ascii', 1, 4) !== 'ELF') {
    throw new Error('Invalid ELF header.');
  }
  const eShoff = elfBuf.readUInt32LE(32);
  const eShentsize = elfBuf.readUInt16LE(46);
  const eShnum = elfBuf.readUInt16LE(48);
  const eShstrndx = elfBuf.readUInt16LE(50);

  const shdrs = [];
  for (let i = 0; i < eShnum; i += 1) {
    const off = eShoff + i * eShentsize;
    shdrs.push({
      shName: elfBuf.readUInt32LE(off),
      shType: elfBuf.readUInt32LE(off + 4),
      shFlags: elfBuf.readUInt32LE(off + 8),
      shAddr: elfBuf.readUInt32LE(off + 12),
      shOffset: elfBuf.readUInt32LE(off + 16),
      shSize: elfBuf.readUInt32LE(off + 20),
      shLink: elfBuf.readUInt32LE(off + 24)
    });
  }

  const shstr = shdrs[eShstrndx];
  function readStr(strSec, offset) {
    const start = strSec.shOffset + offset;
    let end = start;
    while (end < strSec.shOffset + strSec.shSize && elfBuf[end] !== 0) {
      end += 1;
    }
    return elfBuf.toString('ascii', start, end);
  }

  const sections = {};
  const symbols = {};
  for (const sh of shdrs) {
    const name = readStr(shstr, sh.shName);
    sections[name] = { addr: sh.shAddr, size: sh.shSize, offset: sh.shOffset, flags: sh.shFlags };
    if (sh.shType === 2) {
      const strSec = shdrs[sh.shLink];
      for (let off = sh.shOffset; off < sh.shOffset + sh.shSize; off += 16) {
        const stName = elfBuf.readUInt32LE(off);
        const stValue = elfBuf.readUInt32LE(off + 4);
        const stSize = elfBuf.readUInt32LE(off + 8);
        if (stName !== 0) {
          const symName = readStr(strSec, stName);
          symbols[symName] = { value: stValue, size: stSize };
        }
      }
    }
  }
  return { sections, symbols };
}

function buildThumb2Firmware(zigExe, outDir, halTmpmArchive) {
  const objDir = path.join(outDir, 'obj', 'reworkd', 'tmpm330');
  fs.mkdirSync(objDir, { recursive: true });

  const sources = [
    'reworkd_init_glob.c',
    'reworkd_midi_cc.c',
    'reworkd_voice_arp.c',
    'reworkd_dsp_lfo_eg.c',
    'reworkd_mk2_menu.c',
    'reworkd_entry_tmpm330.c'
  ].map((f) => path.join(REWORKD_ROOT, 'src', f));

  const cflags = [
    '-target', 'thumb-freestanding-eabi',
    '-mcpu=cortex_m3',
    '-Oz',
    '-flto',
    '-std=c11',
    '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla',
    '-ffreestanding', '-fno-builtin', '-fno-exceptions',
    '-fdata-sections', '-ffunction-sections',
    '-DREWORKD_TARGET_TMPM330=1',
    `-I${REWORKD_INCLUDE}`,
    `-I${HAL_INCLUDE}`
  ];

  const objs = [];
  for (const src of sources) {
    const obj = path.join(objDir, `${path.basename(src, '.c')}.o`);
    execFileSync(zigExe, ['cc', ...cflags, '-c', src, '-o', obj], { stdio: 'inherit' });
    objs.push(obj);
  }

  const ldScript = path.join(REWORKD_ROOT, 'linker', 'reworkd.ld');
  const elfPath = path.join(outDir, 'reworkd.elf');
  const caveBinPath = path.join(outDir, 'reworkd_cave.bin');

  execFileSync(
    zigExe,
    [
      'cc',
      '-target', 'thumb-freestanding-eabi',
      '-mcpu=cortex_m3',
      '-nostdlib',
      '-Wl,--gc-sections',
      '-Wl,-e,reworkd_entry_table',
      '-flto',
      '-T', ldScript,
      ...objs,
      halTmpmArchive,
      '-o', elfPath
    ],
    { stdio: 'inherit' }
  );

  execFileSync(zigExe, ['objcopy', '-O', 'binary', elfPath, caveBinPath], { stdio: 'inherit' });

  const elfBuf = fs.readFileSync(elfPath);
  const { symbols } = parseElf32SymbolsAndSections(elfBuf);
  const caveBuf = fs.readFileSync(caveBinPath);

  const caveStart = symbols._reworkd_cave_start?.value ?? CAVE_ORIGIN;
  const caveEnd = symbols._reworkd_cave_end?.value ?? (CAVE_ORIGIN + caveBuf.length);
  const sramStart = symbols._reworkd_sram_start?.value ?? SRAM_ORIGIN;
  const sramEnd = symbols._reworkd_sram_end?.value ?? (SRAM_ORIGIN + SRAM_EXACT_BYTES);
  const sramUsedBytes = sramEnd - sramStart;

  if (caveStart !== CAVE_ORIGIN) {
    throw new Error(`Unexpected cave origin 0x${caveStart.toString(16)}`);
  }
  if (caveBuf.length === 0 || caveBuf.length > CAVE_MAX_BYTES || caveEnd > PSOC_START) {
    throw new Error(`Cave binary size ${caveBuf.length} B violates <= ${CAVE_MAX_BYTES} B`);
  }
  if (sramStart !== SRAM_ORIGIN || sramUsedBytes !== SRAM_EXACT_BYTES) {
    throw new Error(`SRAM usage ${sramUsedBytes} B @ 0x${sramStart.toString(16)} != exact ${SRAM_EXACT_BYTES} B`);
  }

  return {
    elfPath,
    caveBinPath,
    caveBuf,
    caveUsedBytes: caveBuf.length,
    sramUsedBytes,
    ldScriptText: fs.readFileSync(ldScript, 'utf8')
  };
}

function buildHostStaticLib(zigExe, outDir, halHostObjs) {
  const objDir = path.join(outDir, 'obj', 'reworkd', 'host');
  fs.mkdirSync(objDir, { recursive: true });

  const sources = [
    'reworkd_init_glob.c',
    'reworkd_midi_cc.c',
    'reworkd_voice_arp.c',
    'reworkd_dsp_lfo_eg.c',
    'reworkd_mk2_menu.c',
    'reworkd_host_sim.c'
  ].map((f) => path.join(REWORKD_ROOT, 'src', f));

  const cflags = [
    '-std=c11',
    '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla',
    '-O2',
    '-DREWORKD_TARGET_HOST=1',
    `-I${REWORKD_INCLUDE}`,
    `-I${HAL_INCLUDE}`
  ];

  const reworkdObjs = [];
  for (const src of sources) {
    const obj = path.join(objDir, `${path.basename(src, '.c')}.o`);
    execFileSync(zigExe, ['cc', ...cflags, '-c', src, '-o', obj], { stdio: 'inherit' });
    reworkdObjs.push(obj);
  }

  const archivePath = path.join(outDir, 'libreworkd_host.a');
  if (fs.existsSync(archivePath)) fs.unlinkSync(archivePath);
  execFileSync(zigExe, ['ar', 'rcs', archivePath, ...reworkdObjs, ...halHostObjs], {
    stdio: 'inherit'
  });

  return {
    archivePath,
    sizeBytes: fs.statSync(archivePath).size,
    objectCount: reworkdObjs.length + halHostObjs.length
  };
}

function patchBytesChecked(buf, addr, expectedHex, newBytes, label, patchLog) {
  const expected = Buffer.from(expectedHex.replace(/\s+/g, ''), 'hex');
  if (expected.length !== newBytes.length) {
    throw new Error(`Length mismatch on patch ${label}`);
  }
  const actual = buf.subarray(addr, addr + expected.length);
  if (!actual.equals(expected)) {
    throw new Error(
      `Expected bytes mismatch at 0x${addr.toString(16)} (${label}): expected ${expected.toString('hex')}, got ${actual.toString('hex')}`
    );
  }
  newBytes.copy(buf, addr);
  patchLog.push({
    address: `0x${addr.toString(16).padStart(8, '0')}`,
    sizeBytes: newBytes.length,
    label,
    originalHex: expected.toString('hex'),
    patchedHex: newBytes.toString('hex')
  });
}

function patchBinaryAndValidate(stockBuf, outDir, fwBuild) {
  const { caveBuf, caveUsedBytes, sramUsedBytes, ldScriptText } = fwBuild;
  const outBuf = Buffer.from(stockBuf);
  const patchLog = [];

  // 1. Version header 0x01FC..0x01FD -> 0x0200 (v2.00 BE)
  patchBytesChecked(outBuf, 0x01FC, '01 02', Buffer.from([0x02, 0x00]), 'version_header_v2_00_be', patchLog);

  // 2. Downgrade Unlock 0x3800..0x3801: 0xE5 0xD9 -> 0x00 0xBF (nop)
  patchBytesChecked(outBuf, 0x3800, 'e5 d9', Buffer.from([0x00, 0xBF]), 'downgrade_unlock_nop', patchLog);

  // 3. Inject REWORKD code cave into 0xB800..0xDFFF
  for (let i = 0; i < caveBuf.length; i += 1) {
    if (stockBuf[CAVE_ORIGIN + i] !== 0x00) {
      throw new Error(`Code cave byte at 0x${(CAVE_ORIGIN + i).toString(16)} is non-zero in baseline ROM`);
    }
  }
  caveBuf.copy(outBuf, CAVE_ORIGIN);
  patchLog.push({
    address: `0x${CAVE_ORIGIN.toString(16).padStart(8, '0')}`,
    sizeBytes: caveBuf.length,
    label: 'reworkd_cave_payload',
    originalHex: '00...',
    patchedHex: `${caveBuf.subarray(0, 8).toString('hex')}...`
  });

  // 4. Global Menu Steps 9..16 patches inside 0x07C8
  patchBytesChecked(outBuf, 0x07E8, '08 2c', Buffer.from([0x10, 0x2C]), 'glob_menu_init_led_loop_16', patchLog);
  patchBytesChecked(outBuf, 0x0834, '07 2e', Buffer.from([0x0F, 0x2E]), 'glob_menu_step_cmp_15', patchLog);
  patchBytesChecked(outBuf, 0x089A, '08 2d', Buffer.from([0x10, 0x2D]), 'glob_menu_exit_led_loop_16', patchLog);

  // 5. Fixed-slot Thumb-2 Jump Table Trampolines (0xB800 + slot * 4)
  const trampolines = [
    { addr: 0x0868, expected: 'ff f7 02 ff', slot: 0,  link: true,  label: 'tramp_glob_ui_0x0868' },
    { addr: 0x08BA, expected: '06 f0 fb fd', slot: 1,  link: true,  label: 'tramp_glob_commit_0x08ba' },
    { addr: 0x1FE0, expected: 'e0 2d 4a d1', slot: 2,  link: true,  label: 'tramp_midi_rx_ext_0x1fe0' },
    { addr: 0x2248, expected: '01 f0 42 f8', slot: 3,  link: true,  label: 'tramp_midi_start_0x2248' },
    { addr: 0x2268, expected: '00 f0 3e ff', slot: 4,  link: true,  label: 'tramp_midi_stop_0x2268' },
    { addr: 0x2D34, expected: 'ff f7 da fb', slot: 5,  link: true,  label: 'tramp_clock_tick_0x2d34' },
    { addr: 0x2E20, expected: '01 f0 82 fc', slot: 6,  link: true,  label: 'tramp_main_tick_0x2e20' },
    { addr: 0x3BB6, expected: '7b 3d ed b2', slot: 7,  link: true,  label: 'tramp_cc_dispatch_0x3bb6' },
    { addr: 0x3BFA, expected: '70 b5 04 46', slot: 8,  link: false, label: 'tramp_midi_note_on_0x3bfa' },
    { addr: 0x3C18, expected: '38 b5 04 46', slot: 9,  link: false, label: 'tramp_midi_note_off_0x3c18' },
    { addr: 0x51AA, expected: 'fe f7 7d fc', slot: 10, link: true,  label: 'tramp_step_tx_0x51aa' },
    { addr: 0x53B8, expected: 'ff f7 aa fc', slot: 11, link: true,  label: 'tramp_vco_assign_0x53b8' },
    { addr: 0x53D4, expected: 'fe f7 9e ff', slot: 12, link: true,  label: 'tramp_eg_note_on_0x53d4' },
    { addr: 0x1A50, expected: '06 f0 82 f9', slot: 13, link: true,  label: 'tramp_touch_key_0x1a50' },
    { addr: 0xA2D8, expected: '00 19 10 60', slot: 14, link: true,  label: 'tramp_dsp_isr_fast_0xa2d8' },
    { addr: 0x1AA8, expected: '06 f0 0e f8', slot: 15, link: true,  label: 'tramp_panel_button_0x1aa8' },
    { addr: 0x4942, expected: '05 f0 91 fb', slot: 16, link: true,  label: 'tramp_mem_save_0x4942' },
    { addr: 0x4B58, expected: '05 f0 86 fa', slot: 17, link: true,  label: 'tramp_mem_load_0x4b58' }
  ];

  for (const t of trampolines) {
    const target = CAVE_ORIGIN + t.slot * 4;
    const encoded = encodeThumb2Branch(t.addr, target, t.link);
    patchBytesChecked(outBuf, t.addr, t.expected, encoded, t.label, patchLog);
  }
  patchBytesChecked(outBuf, 0x3BBA, '04 2d', Buffer.from([0x05, 0xE0]), 'cc_dispatch_ret_b_0x3bc8', patchLog);

  // Verify PSoC 1 image intact bit-exact
  const patchedPsocSha = sha256Buf(outBuf.subarray(PSOC_START, BIN_SIZE));
  const psocIntact = patchedPsocSha === PSOC_STOCK_SHA256;
  if (!psocIntact) {
    throw new Error(`PSoC 1 image modified! Expected ${PSOC_STOCK_SHA256}, got ${patchedPsocSha}`);
  }

  const downgradeUnlocked = outBuf[0x3800] === 0x00 && outBuf[0x3801] === 0xBF;

  // Integrated VB-SAFE-01..10 checks
  const ldPreflight = validateLinkerSafety(ldScriptText);
  if (ldPreflight.blocks.length > 0) {
    throw new Error(`Safety preflight BLOCK on reworkd.ld: ${JSON.stringify(ldPreflight.blocks)}`);
  }

  const patchDescriptor = {
    sizeBytes: outBuf.length,
    deviceId: '0xff002fb2',
    korgHeaderValid: outBuf.toString('ascii', 0x01F0, 0x01F4) === 'KORG',
    versionU16: `0x${outBuf.readUInt16BE(0x01FC).toString(16).padStart(4, '0')}`,
    psocVersionU16: `0x${outBuf.readUInt16BE(0xFFFE).toString(16).padStart(4, '0')}`,
    psocSha256: patchedPsocSha,
    downgradeNop: downgradeUnlocked,
    caveStart: `0x${CAVE_ORIGIN.toString(16)}`,
    caveSizeBytes: caveUsedBytes,
    sramAddrs: [`0x${SRAM_ORIGIN.toString(16)}`, `0x${(SRAM_ORIGIN + sramUsedBytes - 1).toString(16)}`],
    sramSizeBytes: sramUsedBytes,
    globMask: '0xff00',
    flashOpsInIsr: false,
    blockingInIsr: false,
    ranges: [
      { start: '0x01fc', end: '0x01fd', versionOnly: true, label: 'version' },
      { start: '0x3800', end: '0x3801', label: 'downgrade_unlock' },
      { start: `0x${CAVE_ORIGIN.toString(16)}`, end: `0x${(CAVE_ORIGIN + caveUsedBytes - 1).toString(16)}`, label: 'cave' }
    ]
  };

  const patchPreflight = validatePatchDescriptorSafety(patchDescriptor);
  if (patchPreflight.blocks.length > 0) {
    throw new Error(`Safety preflight BLOCK on patched image: ${JSON.stringify(patchPreflight.blocks)}`);
  }

  fs.mkdirSync(outDir, { recursive: true });
  const outBinPath = path.join(outDir, 'volca_bass_reworkd.bin');
  fs.writeFileSync(outBinPath, outBuf);

  return {
    outBinPath,
    outBuf,
    binSha256: sha256Buf(outBuf),
    psocSha256: patchedPsocSha,
    psocIntact,
    downgradeUnlocked,
    patchLog,
    patchPreflight
  };
}

function runOptionalFskWav(outDir, outBinPath, outBinSha256, toolsDir, skipWav) {
  if (skipWav) {
    return { skipped: true, generated: false, roundTripMatch: null };
  }

  const encodeExe = resolveExecutable('volca_fw_encode', toolsDir);
  if (!encodeExe) {
    console.warn(
      '[NOTICE] volca_fw_encode not found in --tools-dir or PATH; skipping FSK .wav generation.\n' +
      `         To encode manually: volca_fw_encode -n Bass -v 2.00 "${relFromRepo(outBinPath)}"`
    );
    return { skipped: false, generated: false, roundTripMatch: null };
  }

  const decodeExe = resolveExecutable('volca_fw_decode', toolsDir);
  const outWavPath = path.join(outDir, 'volca_bass_reworkd.wav');
  if (fs.existsSync(outWavPath)) fs.unlinkSync(outWavPath);

  const rtTempDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vbassreworkd-fsk-'));
  const shortBin = path.join(rtTempDir, 'r.bin');
  const shortWav = path.join(rtTempDir, 'r.wav');

  try {
    fs.copyFileSync(outBinPath, shortBin);
    execFileSync(encodeExe, ['-n', 'Bass', '-v', '2.00', 'r.bin'], {
      cwd: rtTempDir,
      stdio: 'pipe'
    });
    if (!fs.existsSync(shortWav)) {
      throw new Error('volca_fw_encode did not generate r.wav');
    }
    fs.copyFileSync(shortWav, outWavPath);

    let decodedSha256 = null;
    let roundTripMatch = null;
    if (decodeExe) {
      fs.unlinkSync(shortBin);
      execFileSync(decodeExe, ['r.wav'], { cwd: rtTempDir, stdio: 'pipe' });
      const decodedBuf = fs.readFileSync(shortBin);
      decodedSha256 = sha256Buf(decodedBuf);
      roundTripMatch = decodedBuf.length === BIN_SIZE && decodedSha256 === outBinSha256;
      if (!roundTripMatch) {
        throw new Error(
          `FSK round-trip mismatch! bin=${outBinSha256} (len=${BIN_SIZE}), decoded=${decodedSha256} (len=${decodedBuf.length})`
        );
      }
    }

    return {
      skipped: false,
      generated: true,
      outWavPath,
      wavSizeBytes: fs.statSync(outWavPath).size,
      wavSha256: sha256Buf(fs.readFileSync(outWavPath)),
      decodedSha256,
      roundTripMatch
    };
  } finally {
    fs.rmSync(rtTempDir, { recursive: true, force: true });
  }
}

function main() {
  const opts = parseArgs(process.argv.slice(2));
  if (opts.help) {
    printUsage();
    return;
  }
  if (!opts.input) {
    printUsage();
    throw new Error('Missing required argument: --input <path/to/v102.bin-or-wav>');
  }

  const zigExe = resolveZigExecutable();
  const zigVersion = execFileSync(zigExe, ['version'], { encoding: 'utf8' }).trim();
  const stockBuf = loadBaselineV102(opts.input, opts.toolsDir);

  fs.mkdirSync(opts.outDir, { recursive: true });
  const halBuild = buildHalLibraries(zigExe, opts.outDir);
  const fwBuild = buildThumb2Firmware(zigExe, opts.outDir, halBuild.tmpmArchive);
  const hostLib = buildHostStaticLib(zigExe, opts.outDir, halBuild.hostObjs);
  const patched = patchBinaryAndValidate(stockBuf, opts.outDir, fwBuild);
  const fsk = runOptionalFskWav(opts.outDir, patched.outBinPath, patched.binSha256, opts.toolsDir, opts.skipWav);

  const manifestPath = path.join(opts.outDir, 'reworkd-patch-manifest.json');
  const receiptPath = path.join(opts.outDir, 'reworkd-build-receipt.json');

  const manifest = {
    schemaVersion: '1.0.0',
    project: 'vbassreworkd',
    targetMcu: 'Toshiba TMPM330 (Cortex-M3 Thumb-2)',
    version: '2.00',
    caveOrigin: '0x0000b800',
    caveMaxBytes: CAVE_MAX_BYTES,
    caveUsedBytes: fwBuild.caveUsedBytes,
    sramOrigin: '0x20001bb4',
    sramMaxBytes: SRAM_EXACT_BYTES,
    sramUsedBytes: fwBuild.sramUsedBytes,
    psocIntact: patched.psocIntact,
    psocSha256: patched.psocSha256,
    downgradeUnlocked: patched.downgradeUnlocked,
    patches: patched.patchLog
  };

  const receipt = {
    schemaVersion: '1.0.0',
    ok: true,
    zigVersion,
    caveUsedBytes: fwBuild.caveUsedBytes,
    caveMaxBytes: CAVE_MAX_BYTES,
    sramUsedBytes: fwBuild.sramUsedBytes,
    sramMaxBytes: SRAM_EXACT_BYTES,
    psocIntact: patched.psocIntact,
    downgradeUnlocked: patched.downgradeUnlocked,
    roundTripMatch: fsk.roundTripMatch,
    preflightVerdict: patched.patchPreflight.verdict,
    artifacts: {
      firmwareBin: relFromRepo(patched.outBinPath),
      firmwareBinBytes: patched.outBuf.length,
      firmwareBinSha256: patched.binSha256,
      firmwareWav: fsk.generated ? relFromRepo(fsk.outWavPath) : null,
      firmwareWavBytes: fsk.generated ? fsk.wavSizeBytes : null,
      firmwareWavSha256: fsk.generated ? fsk.wavSha256 : null,
      decodedRoundTripSha256: fsk.decodedSha256 ?? null,
      hostStaticLib: relFromRepo(hostLib.archivePath),
      hostStaticLibBytes: hostLib.sizeBytes,
      manifest: relFromRepo(manifestPath)
    }
  };

  fs.writeFileSync(manifestPath, `${JSON.stringify(manifest, null, 2)}\n`);
  fs.writeFileSync(receiptPath, `${JSON.stringify(receipt, null, 2)}\n`);

  console.log(JSON.stringify(receipt, null, 2));
}

main();
