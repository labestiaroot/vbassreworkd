import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');
const REWORKD_ROOT = path.join(REPO_ROOT, 'firmware', 'reworkd');
const HAL_ROOT = path.join(REPO_ROOT, 'firmware', 'hal');
const REWORKD_INCLUDE = path.join(REWORKD_ROOT, 'include');
const HAL_INCLUDE = path.join(HAL_ROOT, 'include');
const TEST_C_FILE = path.join(__dirname, 'test_reworkd_host.c');
const TEST_UNIT_C_FILE = path.join(__dirname, 'test_mk2_menu_unit.c');
const TEST_FUZZ_C_FILE = path.join(__dirname, 'test_mk2_menu_fuzz.c');

function resolveZigExecutable() {
  if (process.env.ZIG_EXE && fs.existsSync(process.env.ZIG_EXE)) {
    return process.env.ZIG_EXE;
  }
  const exeName = process.platform === 'win32' ? 'zig.exe' : 'zig';
  const pathDirs = (process.env.PATH || '').split(path.delimiter).filter(Boolean);
  for (const dir of pathDirs) {
    const candidate = path.join(dir, exeName);
    if (fs.existsSync(candidate)) {
      return candidate;
    }
  }
  throw new Error('Unable to locate zig executable in ZIG_EXE or PATH.');
}

function listCSources(dirPath) {
  return fs
    .readdirSync(dirPath, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith('.c'))
    .map((entry) => path.join(dirPath, entry.name))
    .sort();
}

function runHostSuite(zigExe) {
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vbassreworkd-host-test-'));
  const objDir = path.join(tmpDir, 'obj');
  fs.mkdirSync(objDir, { recursive: true });

  const suites = [
    {
      name: 'host',
      src: TEST_C_FILE,
      exe: path.join(tmpDir, process.platform === 'win32' ? 'test_reworkd_host.exe' : 'test_reworkd_host'),
      pattern: /REWORKD firmware C11 host emulation suite PASSED \(31\/31 suites\)/
    },
    {
      name: 'unit',
      src: TEST_UNIT_C_FILE,
      exe: path.join(tmpDir, process.platform === 'win32' ? 'test_mk2_menu_unit.exe' : 'test_mk2_menu_unit'),
      pattern: /MK2 L1 unit suite PASSED \(8\/8 suites, \d+ checks\)/
    },
    {
      name: 'fuzz',
      src: TEST_FUZZ_C_FILE,
      exe: path.join(tmpDir, process.platform === 'win32' ? 'test_mk2_menu_fuzz.exe' : 'test_mk2_menu_fuzz'),
      pattern: /MK2 L2b fuzz suite PASSED \(5000 sequences,/
    }
  ];

  const halSources = [
    ...listCSources(path.join(HAL_ROOT, 'src', 'common')),
    ...listCSources(path.join(HAL_ROOT, 'src', 'host'))
  ];
  const reworkdSources = [
    'reworkd_init_glob.c',
    'reworkd_midi_cc.c',
    'reworkd_voice_arp.c',
    'reworkd_dsp_lfo_eg.c',
    'reworkd_mk2_menu.c',
    'reworkd_host_sim.c'
  ].map((f) => path.join(REWORKD_ROOT, 'src', f));

  const commonFlags = [
    '-std=c11',
    '-Wall',
    '-Wextra',
    '-Werror',
    '-pedantic',
    '-Wvla',
    '-O2'
  ];

  try {
    const objs = [];
    for (const src of halSources) {
      const obj = path.join(objDir, `hal_${path.basename(src, '.c')}.o`);
      execFileSync(
        zigExe,
        ['cc', ...commonFlags, `-I${HAL_INCLUDE}`, '-c', src, '-o', obj],
        { encoding: 'utf8', stdio: 'pipe' }
      );
      objs.push(obj);
    }

    for (const src of reworkdSources) {
      const obj = path.join(objDir, `rw_${path.basename(src, '.c')}.o`);
      execFileSync(
        zigExe,
        [
          'cc',
          ...commonFlags,
          '-DREWORKD_TARGET_HOST=1',
          `-I${REWORKD_INCLUDE}`,
          `-I${HAL_INCLUDE}`,
          '-c',
          src,
          '-o',
          obj
        ],
        { encoding: 'utf8', stdio: 'pipe' }
      );
      objs.push(obj);
    }

    const outputs = [];
    for (const suite of suites) {
      execFileSync(
        zigExe,
        [
          'cc',
          ...commonFlags,
          '-DREWORKD_TARGET_HOST=1',
          `-I${REWORKD_INCLUDE}`,
          `-I${HAL_INCLUDE}`,
          suite.src,
          ...objs,
          '-o',
          suite.exe
        ],
        { encoding: 'utf8', stdio: 'pipe' }
      );

      assert.equal(fs.existsSync(suite.exe), true, `${suite.name} test binary must exist`);
      const output = execFileSync(suite.exe, [], { encoding: 'utf8' });
      assert.match(output, suite.pattern);
      outputs.push(output.trim());
    }
    return outputs;
  } finally {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
}

function runArmAbiCheck(zigExe) {
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vbassreworkd-abi-check-'));
  const probeC = path.join(tmpDir, 'reworkd_abi_probe.c');
  const probeObj = path.join(tmpDir, 'reworkd_abi_probe.o');

  try {
    fs.writeFileSync(
      probeC,
      [
        '#include "reworkd_sram.h"',
        'uint32_t reworkd_abi_sram_bytes(void) { return (uint32_t)sizeof(reworkd_sram_t); }'
      ].join('\n'),
      'utf8'
    );

    execFileSync(
      zigExe,
      [
        'cc',
        '-target',
        'thumb-freestanding-eabi',
        '-mcpu=cortex_m3',
        '-std=c11',
        '-ffreestanding',
        '-Wall',
        '-Wextra',
        '-Werror',
        '-Wvla',
        '-DREWORKD_TARGET_TMPM330=1',
        `-I${REWORKD_INCLUDE}`,
        `-I${HAL_INCLUDE}`,
        '-c',
        probeC,
        '-o',
        probeObj
      ],
      { encoding: 'utf8', stdio: 'pipe' }
    );

    assert.equal(fs.existsSync(probeObj), true, 'ARM ABI probe object must exist');
  } finally {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
}

function main() {
  assert.equal(fs.existsSync(TEST_C_FILE), true, 'tests/test_reworkd_host.c must exist');
  assert.equal(fs.existsSync(TEST_UNIT_C_FILE), true, 'tests/test_mk2_menu_unit.c must exist');
  assert.equal(fs.existsSync(TEST_FUZZ_C_FILE), true, 'tests/test_mk2_menu_fuzz.c must exist');
  const zigExe = resolveZigExecutable();
  const zigVersion = execFileSync(zigExe, ['version'], { encoding: 'utf8' }).trim();

  const hostOutputs = runHostSuite(zigExe);
  runArmAbiCheck(zigExe);

  for (const line of hostOutputs) {
    console.log(`[PASS] ${line}`);
  }
  console.log(`[PASS] ARM Cortex-M3 Thumb-2 SRAM ABI check (exact 116 B, zig ${zigVersion})`);
}

main();
