#!/usr/bin/env node
// Drive a PS Vita running vita-agent-bridge (https://github.com/hotdog-face/vita-agent-bridge).
// Node port of cli/vita.py, because this machine has no Python.
//
//   node tools/vita.js status
//   node tools/vita.js shot shot.png [--half]
//   node tools/vita.js tap 480 272 [ms]
//   node tools/vita.js press cross
//   node tools/vita.js hold up,cross 600
//   node tools/vita.js launch MODFLWC01 [force]
//   node tools/vita.js ls ux0:data
//   node tools/vita.js get ux0:path local
//   node tools/vita.js put local ux0:path
//   node tools/vita.js rm ux0:path | mkdir ux0:path | stat ux0:path
//   node tools/vita.js awake 1 | battery | unlock | close TITLEID | df ux0:
//
// Host: --host or VITA_HOST. Token: --token, VITA_TOKEN, or VITA_TOKEN_FILE
// (default ~/.vita-agent-token).
'use strict';

const net = require('node:net');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const crypto = require('node:crypto');
const zlib = require('node:zlib');

const PORT = 1348;
const BUTTONS = {
  select: 0x1, l3: 0x2, r3: 0x4, start: 0x8, up: 0x10, right: 0x20,
  down: 0x40, left: 0x80, l2: 0x100, r2: 0x200,
  l: 0x400, l1: 0x400, r: 0x800, r1: 0x800, triangle: 0x1000, circle: 0x2000,
  cross: 0x4000, square: 0x8000, ps: 0x10000, volup: 0x100000, voldown: 0x200000,
};

function readToken(opts) {
  if (opts.token) return opts.token.trim();
  if (process.env.VITA_TOKEN) return process.env.VITA_TOKEN.trim();
  const p = process.env.VITA_TOKEN_FILE || path.join(os.homedir(), '.vita-agent-token');
  let v;
  try {
    v = fs.readFileSync(p, 'utf8').trim();
  } catch (e) {
    throw new Error(`No token: set VITA_TOKEN, or put it in ${p}`);
  }
  if (v.length !== 64) throw new Error(`Token in ${p} must be exactly 64 characters`);
  return v;
}

function connect(opts, command, timeout = 15000) {
  return new Promise((resolve, reject) => {
    const sock = net.createConnection({ host: opts.host, port: PORT });
    sock.setTimeout(timeout, () => sock.destroy(new Error('timeout talking to the Vita')));
    sock.once('error', reject);
    sock.once('connect', () => {
      sock.removeListener('error', reject);
      sock.write(`AUTH ${opts.token} ${command}\n`);
      resolve(sock);
    });
  });
}

// Read one line (up to 512 bytes) from a socket, byte by byte so no bytes of the
// payload after it are lost.
function readLine(sock, timeout = 15000) {
  return new Promise((resolve, reject) => {
    let out = '';
    const onData = (chunk) => {
      for (const b of chunk) {
        if (b === 0x0a) {
          cleanup();
          sock.unshift(pending);
          resolve(out);
          return;
        }
        out += String.fromCharCode(b);
        if (out.length > 511) {
          cleanup();
          reject(new Error('reply line too long'));
          return;
        }
      }
      pending = Buffer.alloc(0);
    };
    let pending = Buffer.alloc(0);
    const cleanup = () => {
      sock.removeListener('data', onData);
      sock.removeListener('error', onError);
      sock.pause();
    };
    const onError = (e) => { cleanup(); reject(e); };
    sock.on('data', onData);
    sock.on('error', onError);
    sock.setTimeout(timeout, () => { cleanup(); reject(new Error('timeout reading reply')); });
    sock.resume();
  });
}

function readExact(sock, n) {
  return new Promise((resolve, reject) => {
    const parts = [];
    let got = 0;
    const onData = (chunk) => {
      parts.push(chunk);
      got += chunk.length;
      if (got >= n) {
        const buf = Buffer.concat(parts);
        cleanup();
        if (buf.length > n) sock.unshift(buf.subarray(n));
        resolve(buf.subarray(0, n));
      }
    };
    const cleanup = () => {
      sock.removeListener('data', onData);
      sock.removeListener('error', onError);
      sock.pause();
    };
    const onError = (e) => { cleanup(); reject(e); };
    sock.on('data', onData);
    sock.on('error', onError);
    sock.setTimeout(60000, () => { cleanup(); reject(new Error('timeout reading data')); });
    sock.resume();
  });
}

async function line(opts, command, timeout) {
  const sock = await connect(opts, command, timeout);
  try {
    return await readLine(sock, timeout);
  } finally {
    sock.destroy();
  }
}

async function listing(opts, remote) {
  const sock = await connect(opts, `ls ${remote}`, 60000);
  const rows = [];
  try {
    for (;;) {
      const text = await readLine(sock, 60000);
      if (text.startsWith('OK ls')) return rows;
      if (text.startsWith('ERR')) throw new Error(text);
      const first = text.indexOf(' ');
      const second = text.indexOf(' ', first + 1);
      rows.push({
        dir: text.slice(0, first) === 'd',
        size: Number(text.slice(first + 1, second)),
        name: text.slice(second + 1),
      });
    }
  } finally {
    sock.destroy();
  }
}

function png(width, height, rgba) {
  const stride = width * 4;
  const raw = Buffer.alloc((stride + 1) * height);
  for (let y = 0; y < height; y++) {
    raw[y * (stride + 1)] = 0;
    rgba.copy(raw, y * (stride + 1) + 1, y * stride, (y + 1) * stride);
  }
  const chunk = (tag, data) => {
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length);
    const body = Buffer.concat([Buffer.from(tag, 'latin1'), data]);
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(zlib.crc32(body) >>> 0);
    return Buffer.concat([len, body, crc]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; ihdr[9] = 6;
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 6 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

async function shot(opts, out, half) {
  const sock = await connect(opts, half ? 'shot half' : 'shot', 60000);
  const planes = [];
  try {
    for (let i = 0; i < 2; i++) {
      const head = await readExact(sock, 24);
      const magic = head.subarray(0, 4).toString('latin1');
      const w = head.readUInt32LE(4), h = head.readUInt32LE(8), size = head.readUInt32LE(20);
      if (magic !== 'VSHT' || !size) { planes.push(null); continue; }
      planes.push({ w, h, px: await readExact(sock, size) });
    }
  } finally {
    sock.destroy();
  }
  const [app, shell] = planes;
  const base = app || shell;
  if (!base) throw new Error('no pixels came back');
  let { w, h, px } = base;
  if (app && shell && app.w === shell.w && app.h === shell.h) {
    px = Buffer.from(app.px);
    const over = shell.px;
    for (let i = 0; i < px.length; i += 4) {
      const a = over[i + 3];
      if (!a) continue;
      for (let c = 0; c < 3; c++) px[i + c] = (over[i + c] * a + px[i + c] * (255 - a)) >> 8;
    }
  }
  fs.writeFileSync(out, png(w, h, px));
  const stem = out.endsWith('.png') ? out.slice(0, -4) : out;
  if (app) fs.writeFileSync(`${stem}.app.png`, png(app.w, app.h, app.px));
  if (shell) fs.writeFileSync(`${stem}.shell.png`, png(shell.w, shell.h, shell.px));
  console.log(`${out} ${w}x${h} app=${!!app} shell=${!!shell}`);
}

function mask(names) {
  let total = 0;
  for (const name of names.split(',')) {
    if (!(name in BUTTONS)) throw new Error(`unknown button ${name} (have: ${Object.keys(BUTTONS).join(', ')})`);
    total |= BUTTONS[name];
  }
  return total;
}

async function put(opts, local, remote) {
  if (fs.statSync(local).isDirectory()) {
    await line(opts, `mkdir ${remote}`, 60000);
    const files = [];
    const walk = (dir) => {
      for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, e.name);
        if (e.isDirectory()) walk(full);
        else files.push(full);
      }
    };
    walk(local);
    for (const full of files.sort()) {
      const rel = path.relative(local, full).split(path.sep).join('/');
      await putFile(opts, full, `${remote.replace(/\/+$/, '')}/${rel}`);
    }
    return `OK put ${files.length} files to ${remote}`;
  }
  return putFile(opts, local, remote);
}

async function putFile(opts, local, remote) {
  const data = fs.readFileSync(local);
  const hash = crypto.createHash('sha256').update(data).digest('hex');
  const sock = await connect(opts, `put ${data.length} ${remote}`, 120000);
  try {
    await new Promise((resolve, reject) => {
      sock.write(data, () => resolve());
      sock.once('error', reject);
    });
    const reply = await readLine(sock, 120000);
    if (!reply.startsWith('OK put')) throw new Error(reply || 'put: no reply');
    const got = reply.split('sha256=').pop();
    if (got !== hash) throw new Error(`put ${remote}: checksum mismatch (${reply})`);
    return reply;
  } finally {
    sock.destroy();
  }
}

async function get(opts, remote, local) {
  const st = await line(opts, `stat ${remote}`, 60000);
  if (st.startsWith('OK stat d')) {
    fs.mkdirSync(local, { recursive: true });
    let n = 0;
    for (const row of await listing(opts, remote)) {
      n += await get(opts, `${remote.replace(/\/+$/, '')}/${row.name}`, path.join(local, row.name));
    }
    return n;
  }
  const sock = await connect(opts, `get ${remote}`, 120000);
  try {
    const head = await readLine(sock, 60000);
    if (!head.startsWith('OK get ')) throw new Error(head || 'get: no reply');
    const size = Number(head.split(' ')[2]);
    const data = size ? await readExact(sock, size) : Buffer.alloc(0);
    fs.writeFileSync(local, data);
    return data.length;
  } finally {
    sock.destroy();
  }
}

async function jobRun(opts, command) {
  const first = await line(opts, command, 60000);
  if (!first.startsWith('OK job')) throw new Error(first);
  const id = first.split(' ')[2];
  for (;;) {
    const status = await line(opts, 'job', 60000);
    const parts = status.split(' ');
    if (parts.length > 4 && parts[2] === id && parts[4] !== 'running') {
      if (parts[4] !== 'done') throw new Error(status);
      return status;
    }
    await new Promise((r) => setTimeout(r, 500));
  }
}

function parseArgs(argv) {
  const opts = { host: process.env.VITA_HOST || '', half: false };
  const rest = [];
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--host') opts.host = argv[++i];
    else if (a === '--token') opts.token = argv[++i];
    else if (a === '--half') opts.half = true;
    else rest.push(a);
  }
  return { opts, rest };
}

async function main() {
  const { opts, rest } = parseArgs(process.argv.slice(2));
  const cmd = rest.shift();
  if (!cmd || cmd === 'help' || cmd === '-h' || cmd === '--help') {
    console.log(fs.readFileSync(__filename, 'utf8').split('\n').slice(3, 22).join('\n'));
    return;
  }
  if (!opts.host) {
    console.error('Set VITA_HOST, or pass --host <vita-ip>');
    process.exitCode = 2;
    return;
  }
  opts.token = readToken(opts);

  switch (cmd) {
    case 'shot':
      return shot(opts, rest[0] || 'vita.png', opts.half);
    case 'status': case 'kill-fg': case 'reboot': case 'battery': case 'unlock':
      return console.log(await line(opts, cmd, 30000));
    case 'press':
      return console.log(await line(opts, `hold ${mask(rest[0])} ${rest[1] || 100}`));
    case 'hold':
      return console.log(await line(opts, `hold ${mask(rest[0])} ${rest[1]}`));
    case 'tap':
      return console.log(await line(opts, `touch ${rest[0]} ${rest[1]} ${rest[2] || 120}`));
    case 'swipe':
      return console.log(await line(opts, `swipe ${rest.join(' ')}`));
    case 'stick':
      return console.log(await line(opts, `stick ${rest.join(' ')}`));
    case 'launch':
      return console.log(await line(opts, `launch ${rest.join(' ')}`, 45000));
    case 'awake': case 'df': case 'close': case 'stat': case 'mkdir':
      return console.log(await line(opts, `${cmd} ${rest.join(' ')}`, 60000));
    case 'ls':
      for (const row of await listing(opts, rest[0] || 'ux0:')) {
        console.log(`${row.dir ? 'd' : '-'} ${row.dir ? '' : String(row.size).padStart(10)} ${row.name}`);
      }
      return;
    case 'get': {
      const out = rest[1] || path.basename(String(rest[0]).replace(/\/+$/, '').split(':').pop());
      return console.log(`${out} ${await get(opts, rest[0], out)} bytes`);
    }
    case 'put':
      return console.log(await put(opts, rest[0], rest[1]));
    case 'cp': case 'mv':
      return console.log(await jobRun(opts, `${cmd} ${rest[0]}\t${rest[1]}`));
    case 'rm': case 'sha256':
      return console.log(await jobRun(opts, `${cmd} ${rest[0]}`));
    case 'job':
      return console.log(await line(opts, rest[0] === 'cancel' ? 'job cancel' : 'job'));
    default:
      throw new Error(`unknown command ${cmd} (try help)`);
  }
}

main().catch((e) => {
  console.error(e.message || String(e));
  process.exitCode = 1;
});
