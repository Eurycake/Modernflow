// Pack assets/ + build/eboot.bin into build/modernflow.vpk (plain zip, eboot.bin first).
const fs = require("fs");
const path = require("path");
const zlib = require("zlib");

const root = process.cwd();
const assetsDir = path.join(root, "assets");
const eboot = path.join(root, "build", "eboot.bin");
const out = path.join(root, "build", "modernflow.vpk");

function walk(dir, base, list) {
  for (const name of fs.readdirSync(dir).sort()) {
    const full = path.join(dir, name);
    const rel = base ? base + "/" + name : name;
    if (rel.startsWith("payloads/return_to_launcher") ||
        rel.startsWith("payloads/vita_auto_launcher") ||
        rel === "payloads/plugins/VitaAutoLauncher.suprx" ||
        rel === "payloads/plugins/ValCover.skprx") {
      continue;
    }
    const st = fs.statSync(full);
    if (st.isDirectory()) walk(full, rel, list);
    else list.push({ full, rel });
  }
  return list;
}

const files = [{ full: eboot, rel: "eboot.bin", stored: false }];
// Build build/cart_25d.pak from assets/cart_25d/* matching tools/pack_vpk.py
const artDir = path.join(assetsDir, "cart_25d");
if (fs.existsSync(artDir)) {
  const pakParts = [];
  for (const fn of fs.readdirSync(artDir).sort()) {
    const full = path.join(artDir, fn);
    if (!fs.statSync(full).isFile()) continue;
    const data = fs.readFileSync(full);
    const nb = Buffer.from(fn, "utf8");
    const hdr = Buffer.alloc(1 + nb.length + 4);
    hdr.writeUInt8(nb.length, 0);
    nb.copy(hdr, 1);
    hdr.writeUInt32LE(data.length, 1 + nb.length);
    pakParts.push(hdr, data);
  }
  const pakOut = path.join(root, "build", "cart_25d.pak");
  fs.writeFileSync(pakOut, Buffer.concat(pakParts));
  files.push({ full: pakOut, rel: "cart_25d.pak", stored: true });
}
for (const f of walk(assetsDir, "", [])) {
  if (f.rel.startsWith("cart_25d/")) continue;
  const ext = path.extname(f.rel).toLowerCase();
  f.stored = [".png", ".jpg", ".ogg", ".vpk"].includes(ext);
  files.push(f);
}

const chunks = [];
const central = [];
let offset = 0;
let count = 0;

function dosTime() {
  // 2026-12-10 12:00:00
  const time = (12 << 11) | (0 << 5) | 0;
  const date = ((2026 - 1980) << 9) | (12 << 5) | 10;
  return { time, date };
}
const dt = dosTime();

for (const f of files) {
  const data = fs.readFileSync(f.full);
  const crc = zlib.crc32(data) >>> 0;
  const comp = f.stored ? data : zlib.deflateRawSync(data, { level: 6 });
  const method = f.stored ? 0 : 8;
  const name = Buffer.from(f.rel, "utf8");

  const local = Buffer.alloc(30);
  local.writeUInt32LE(0x04034b50, 0);
  local.writeUInt16LE(20, 4);
  local.writeUInt16LE(0x0800, 6);
  local.writeUInt16LE(method, 8);
  local.writeUInt16LE(dt.time, 10);
  local.writeUInt16LE(dt.date, 12);
  local.writeUInt32LE(crc, 14);
  local.writeUInt32LE(comp.length, 18);
  local.writeUInt32LE(data.length, 22);
  local.writeUInt16LE(name.length, 26);
  local.writeUInt16LE(0, 28);
  chunks.push(local, name, comp);

  const cd = Buffer.alloc(46);
  cd.writeUInt32LE(0x02014b50, 0);
  cd.writeUInt16LE(20, 4);
  cd.writeUInt16LE(20, 6);
  cd.writeUInt16LE(0x0800, 8);
  cd.writeUInt16LE(method, 10);
  cd.writeUInt16LE(dt.time, 12);
  cd.writeUInt16LE(dt.date, 14);
  cd.writeUInt32LE(crc, 16);
  cd.writeUInt32LE(comp.length, 20);
  cd.writeUInt32LE(data.length, 24);
  cd.writeUInt16LE(name.length, 28);
  cd.writeUInt32LE(offset, 42);
  central.push(cd, name);

  offset += local.length + name.length + comp.length;
  count++;
}

const cdBuf = Buffer.concat(central);
const end = Buffer.alloc(22);
end.writeUInt32LE(0x06054b50, 0);
end.writeUInt16LE(count, 8);
end.writeUInt16LE(count, 10);
end.writeUInt32LE(cdBuf.length, 12);
end.writeUInt32LE(offset, 16);

fs.writeFileSync(out, Buffer.concat([...chunks, cdBuf, end]));
console.log("wrote " + out + " (" + count + " entries, " + (fs.statSync(out).size / 1048576).toFixed(2) + " MB)");
