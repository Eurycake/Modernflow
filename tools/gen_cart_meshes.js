// Generates 11 hardware-accurate, logo-free, two-material (Plastic_Shell + Label_UV) .obj meshes
// Scale: 1.0 unit = 100 mm.
const fs = require("fs");
const path = require("path");

class ObjBuilder {
  constructor() {
    this.v = [];
    this.vt = [];
    this.vn = [];
    this.shellTris = [];
    this.labelTris = [];
  }
  addV(x, y, z) { this.v.push([x, y, z]); return this.v.length; }
  addVT(u, v) { this.vt.push([u, v]); return this.vt.length; }
  addVN(nx, ny, nz) {
    const l = Math.hypot(nx, ny, nz) || 1;
    this.vn.push([nx / l, ny / l, nz / l]);
    return this.vn.length;
  }
  pushTri(p0, p1, p2, n0, n1, n2, uv0, uv1, uv2, isLabel) {
    const i0 = this.addV(...p0), i1 = this.addV(...p1), i2 = this.addV(...p2);
    const ni0 = this.addVN(...n0), ni1 = this.addVN(...n1), ni2 = this.addVN(...n2);
    const ti0 = this.addVT(...uv0), ti1 = this.addVT(...uv1), ti2 = this.addVT(...uv2);
    const face = [[i0, ti0, ni0], [i1, ti1, ni1], [i2, ti2, ni2]];
    (isLabel ? this.labelTris : this.shellTris).push(face);
  }
  pushFlatQuad(a, b, c, d, isLabel = false) {
    const ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    const vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    const n = [uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx];
    this.pushTri(a, b, c, n, n, n, [0, 0], [1, 0], [1, 1], isLabel);
    this.pushTri(a, c, d, n, n, n, [0, 0], [1, 1], [0, 1], isLabel);
  }

  // Extrudes a CCW 2D star-shaped polygon with front & back 45-degree bevels
  addExtrudedProfile(pts, thick, bev, insetRatio = 0.94) {
    const hz = thick * 0.5;
    const bz = Math.min(bev, hz * 0.42);
    const iz = hz - bz;

    // Centroid for inner bevel & cap fan
    let cx = 0, cy = 0;
    for (const [x, y] of pts) { cx += x; cy += y; }
    cx /= pts.length; cy /= pts.length;

    const inner = pts.map(([x, y]) => {
      const dx = x - cx, dy = y - cy;
      const len = Math.hypot(dx, dy) || 1;
      const pull = Math.min(bev, len * (1 - insetRatio));
      return [x - (dx / len) * pull, y - (dy / len) * pull];
    });

    const nPts = pts.length;
    const fn = [0, 0, 1], bn = [0, 0, -1];
    for (let i = 0; i < nPts; i++) {
      const j = (i + 1) % nPts;
      const [ox0, oy0] = pts[i], [ox1, oy1] = pts[j];
      const [ix0, iy0] = inner[i], [ix1, iy1] = inner[j];

      // Front cap fan
      this.pushTri([cx, cy, hz], [ix0, iy0, hz], [ix1, iy1, hz], fn, fn, fn, [0,0],[0,0],[0,0], false);
      // Back cap fan (reversed)
      this.pushTri([cx, cy, -hz], [ix1, iy1, -hz], [ix0, iy0, -hz], bn, bn, bn, [0,0],[0,0],[0,0], false);

      // Front bevel
      this.pushFlatQuad([ox0, oy0, iz], [ox1, oy1, iz], [ix1, iy1, hz], [ix0, iy0, hz], false);
      // Side wall
      this.pushFlatQuad([ox0, oy0, -iz], [ox1, oy1, -iz], [ox1, oy1, iz], [ox0, oy0, iz], false);
      // Back bevel
      this.pushFlatQuad([ix0, iy0, -hz], [ix1, iy1, -hz], [ox1, oy1, -iz], [ox0, oy0, -iz], false);
    }
  }

  addBeveledBox(cx, cy, cz, sx, sy, sz, bev) {
    const hx = sx * 0.5, hy = sy * 0.5, hz = sz * 0.5;
    const bx = Math.min(bev, hx * 0.35), by = Math.min(bev, hy * 0.35), bz = Math.min(bev, hz * 0.38);
    const ix = hx - bx, iy = hy - by, iz = hz - bz;
    const q = (a, b, c, d) => this.pushFlatQuad(a, b, c, d, false);
    q([cx-ix,cy-iy,cz+hz], [cx+ix,cy-iy,cz+hz], [cx+ix,cy+iy,cz+hz], [cx-ix,cy+iy,cz+hz]);
    q([cx+ix,cy-iy,cz-hz], [cx-ix,cy-iy,cz-hz], [cx-ix,cy+iy,cz-hz], [cx+ix,cy+iy,cz-hz]);
    q([cx-hx,cy-iy,cz-iz], [cx-hx,cy-iy,cz+iz], [cx-hx,cy+iy,cz+iz], [cx-hx,cy+iy,cz-iz]);
    q([cx+hx,cy-iy,cz+iz], [cx+hx,cy-iy,cz-iz], [cx+hx,cy+iy,cz-iz], [cx+hx,cy+iy,cz+iz]);
    q([cx-ix,cy+hy,cz+iz], [cx+ix,cy+hy,cz+iz], [cx+ix,cy+hy,cz-iz], [cx-ix,cy+hy,cz-iz]);
    q([cx-ix,cy-hy,cz-iz], [cx+ix,cy-hy,cz-iz], [cx+ix,cy-hy,cz+iz], [cx-ix,cy-hy,cz+iz]);
    q([cx-ix,cy+iy,cz+hz], [cx+ix,cy+iy,cz+hz], [cx+ix,cy+hy,cz+iz], [cx-ix,cy+hy,cz+iz]);
    q([cx-ix,cy-hy,cz+iz], [cx+ix,cy-hy,cz+iz], [cx+ix,cy-iy,cz+hz], [cx-ix,cy-iy,cz+hz]);
    q([cx-hx,cy-iy,cz+iz], [cx-ix,cy-iy,cz+hz], [cx-ix,cy+iy,cz+hz], [cx-hx,cy+iy,cz+iz]);
    q([cx+ix,cy-iy,cz+hz], [cx+hx,cy-iy,cz+iz], [cx+hx,cy+iy,cz+iz], [cx+ix,cy+iy,cz+hz]);
    q([cx+ix,cy+iy,cz-hz], [cx-ix,cy+iy,cz-hz], [cx-ix,cy+hy,cz-iz], [cx+ix,cy+hy,cz-iz]);
    q([cx+ix,cy-hy,cz-iz], [cx-ix,cy-hy,cz-iz], [cx-ix,cy-iy,cz-hz], [cx+ix,cy-iy,cz-hz]);
    q([cx-ix,cy-iy,cz-hz], [cx-hx,cy-iy,cz-iz], [cx-hx,cy+iy,cz-iz], [cx-ix,cy+iy,cz-hz]);
    q([cx+hx,cy-iy,cz-iz], [cx+ix,cy-iy,cz-hz], [cx+ix,cy+iy,cz-hz], [cx+hx,cy+iy,cz-iz]);
    q([cx-hx,cy+iy,cz+iz], [cx-ix,cy+hy,cz+iz], [cx-ix,cy+hy,cz-iz], [cx-hx,cy+iy,cz-iz]);
    q([cx+ix,cy+hy,cz+iz], [cx+hx,cy+iy,cz+iz], [cx+hx,cy+iy,cz-iz], [cx+ix,cy+hy,cz-iz]);
    q([cx-ix,cy-hy,cz+iz], [cx-hx,cy-iy,cz+iz], [cx-hx,cy-iy,cz-iz], [cx-ix,cy-hy,cz-iz]);
    q([cx+hx,cy-iy,cz+iz], [cx+ix,cy-hy,cz+iz], [cx+ix,cy-hy,cz-iz], [cx+hx,cy-iy,cz-iz]);
  }

  addLabelQuad(lx, ly, lz, lw, lh) {
    const N = 4;
    const x0 = lx - lw * 0.5, y0 = ly - lh * 0.5;
    const n = [0, 0, 1];
    for (let j = 0; j < N; j++) {
      const v0 = j / N, v1 = (j + 1) / N;
      const py0 = y0 + v0 * lh, py1 = y0 + v1 * lh;
      for (let i = 0; i < N; i++) {
        const u0 = i / N, u1 = (i + 1) / N;
        const px0 = x0 + u0 * lw, px1 = x0 + u1 * lw;
        this.pushTri([px0, py0, lz], [px1, py0, lz], [px1, py1, lz], n, n, n, [u0, v0], [u1, v0], [u1, v1], true);
        this.pushTri([px0, py0, lz], [px1, py1, lz], [px0, py1, lz], n, n, n, [u0, v0], [u1, v1], [u0, v1], true);
      }
    }
  }

  addDiscLabel(outerR, innerR, lblZ, SEGS = 32) {
    const rMid = (innerR + outerR) * 0.5;
    const rs = [innerR, rMid, outerR];
    const fn = [0, 0, 1];
    for (let ring = 0; ring < 2; ring++) {
      const ra = rs[ring], rb = rs[ring + 1];
      for (let i = 0; i < SEGS; i++) {
        const a0 = (i * 2 * Math.PI) / SEGS, a1 = ((i + 1) * 2 * Math.PI) / SEGS;
        const c0 = Math.cos(a0), s0 = Math.sin(a0), c1 = Math.cos(a1), s1 = Math.sin(a1);
        const p00 = [ra*c0, ra*s0, lblZ], p01 = [ra*c1, ra*s1, lblZ];
        const p10 = [rb*c0, rb*s0, lblZ], p11 = [rb*c1, rb*s1, lblZ];
        const u00 = 0.5 + 0.5*(ra/outerR)*c0, v00 = 0.5 + 0.5*(ra/outerR)*s0;
        const u01 = 0.5 + 0.5*(ra/outerR)*c1, v01 = 0.5 + 0.5*(ra/outerR)*s1;
        const u10 = 0.5 + 0.5*(rb/outerR)*c0, v10 = 0.5 + 0.5*(rb/outerR)*s0;
        const u11 = 0.5 + 0.5*(rb/outerR)*c1, v11 = 0.5 + 0.5*(rb/outerR)*s1;
        this.pushTri(p00, p10, p11, fn, fn, fn, [u00, v00], [u10, v10], [u11, v11], true);
        this.pushTri(p00, p11, p01, fn, fn, fn, [u00, v00], [u11, v11], [u01, v01], true);
      }
    }
  }

  addOpticalDisc(outerR, innerR, thick) {
    const SEGS = 32, hz = thick * 0.5;
    for (let i = 0; i < SEGS; i++) {
      const a0 = (i * 2 * Math.PI) / SEGS, a1 = ((i + 1) * 2 * Math.PI) / SEGS;
      const c0 = Math.cos(a0), s0 = Math.sin(a0), c1 = Math.cos(a1), s1 = Math.sin(a1);
      const o00 = [outerR*c0, outerR*s0, -hz], o10 = [outerR*c1, outerR*s1, -hz];
      const o11 = [outerR*c1, outerR*s1,  hz], o01 = [outerR*c0, outerR*s0,  hz];
      const n0 = [c0, s0, 0], n1 = [c1, s1, 0];
      this.pushTri(o00, o10, o11, n0, n1, n1, [0,0],[0,0],[0,0], false);
      this.pushTri(o00, o11, o01, n0, n1, n0, [0,0],[0,0],[0,0], false);
      const bi0 = [innerR*c0, innerR*s0, -hz], bi1 = [innerR*c1, innerR*s1, -hz], bn = [0, 0, -1];
      this.pushTri(bi0, o10, o00, bn, bn, bn, [0,0],[0,0],[0,0], false);
      this.pushTri(bi0, bi1, o10, bn, bn, bn, [0,0],[0,0],[0,0], false);
      const colR = innerR * 1.45;
      const fi0 = [innerR*c0, innerR*s0, hz], fi1 = [innerR*c1, innerR*s1, hz];
      const fc0 = [colR*c0, colR*s0, hz], fc1 = [colR*c1, colR*s1, hz], fn = [0, 0, 1];
      this.pushTri(fi0, fc0, fc1, fn, fn, fn, [0,0],[0,0],[0,0], false);
      this.pushTri(fi0, fc1, fi1, fn, fn, fn, [0,0],[0,0],[0,0], false);
    }
    this.addDiscLabel(outerR * 0.96, innerR * 1.45, hz + 0.003, SEGS);
  }

  toOBJ(name) {
    const out = [`# ModernFlow Hardware-Profile 3D Shell: ${name}`, `o ${name}`];
    for (const [x, y, z] of this.v) out.push(`v ${x.toFixed(5)} ${y.toFixed(5)} ${z.toFixed(5)}`);
    for (const [u, v] of this.vt) out.push(`vt ${u.toFixed(5)} ${v.toFixed(5)}`);
    for (const [nx, ny, nz] of this.vn) out.push(`vn ${nx.toFixed(5)} ${ny.toFixed(5)} ${nz.toFixed(5)}`);
    out.push("usemtl Plastic_Shell");
    for (const f of this.shellTris) out.push(`f ${f.map(([v, t, n]) => `${v}/${t}/${n}`).join(" ")}`);
    out.push("usemtl Label_UV");
    for (const f of this.labelTris) out.push(`f ${f.map(([v, t, n]) => `${v}/${t}/${n}`).join(" ")}`);
    return out.join("\n") + "\n";
  }
}

function archPoints(x0, x1, yBase, yPeak, segs) {
  const pts = [];
  for (let i = 0; i <= segs; i++) {
    const t = i / segs;
    const x = x0 + (x1 - x0) * t;
    const a = Math.PI * (1 - t);
    const y = yBase + (yPeak - yBase) * Math.sin(a * 0.5 + Math.PI * 0.25) * 0 + (yPeak - yBase) * Math.sin(Math.PI * t);
    pts.push([x, y]);
  }
  return pts;
}

const specs = {
  // PS Vita Card: 22x31mm with signature angled top-right corner notch + raised top grip
  vita_card: (b) => {
    const hw = 0.11, hh = 0.155;
    b.addExtrudedProfile([
      [-hw, -hh], [hw, -hh],
      [hw, hh - 0.045], [hw - 0.045, hh], // Top-right 45-degree notch
      [-hw, hh]
    ], 0.026, 0.008);
    b.addBeveledBox(-0.015, hh - 0.014, 0.006, 0.145, 0.018, 0.022, 0.004);
    b.addLabelQuad(0, -0.018, 0.016, 0.175, 0.220);
  },

  // PSP UMD: D-shaped polycarbonate shell (flat bottom, curved semicircular top) + circular disc window
  psp_umd: (b) => {
    const pts = [[-0.325, -0.31], [0.325, -0.31], [0.325, 0.02]];
    for (let i = 0; i <= 14; i++) {
      const a = (Math.PI * i) / 14;
      pts.push([0.325 * Math.cos(a), 0.02 + 0.305 * Math.sin(a)]);
    }
    pts.push([-0.325, 0.02]);
    b.addExtrudedProfile(pts, 0.042, 0.010);
    b.addDiscLabel(0.245, 0.055, 0.024, 28);
  },

  // PS1 Optical Disc
  ps1_disc: (b) => b.addOpticalDisc(0.60, 0.085, 0.018),

  // Game Boy / GBC: 57x65mm with top-right notch + 4 horizontal grip ribs
  gb_cart: (b) => {
    const hw = 0.285, hh = 0.325;
    b.addExtrudedProfile([
      [-hw, -hh], [hw, -hh],
      [hw, hh - 0.065], [hw - 0.065, hh - 0.065], [hw - 0.065, hh], // Top-right cutout
      [-hw, hh]
    ], 0.080, 0.018);
    for (let r = 0; r < 4; r++) b.addBeveledBox(-0.025, 0.20 + r * 0.028, 0.022, 0.42, 0.013, 0.050, 0.004);
    b.addLabelQuad(0, -0.068, 0.044, 0.43, 0.39);
  },

  // GBA: 60x34.5mm with signature flared top grip ears & rounded top corners
  gba_cart: (b) => {
    b.addExtrudedProfile([
      [-0.295, -0.172], [0.295, -0.172],
      [0.295, 0.095], [0.318, 0.115], [0.318, 0.160], [0.295, 0.178],
      [-0.295, 0.178], [-0.318, 0.160], [-0.318, 0.115], [-0.295, 0.095]
    ], 0.078, 0.016);
    b.addLabelQuad(0, -0.018, 0.042, 0.44, 0.22);
  },

  // Nintendo DS: 33x35mm with signature asymmetrical bottom-left chamfer
  nds_cart: (b) => {
    const hw = 0.165, hh = 0.175;
    b.addExtrudedProfile([
      [-hw + 0.042, -hh], [hw, -hh],
      [hw, hh], [-hw, hh],
      [-hw, -hh + 0.042] // Bottom-left chamfer
    ], 0.040, 0.010);
    b.addBeveledBox(0, hh - 0.018, 0.005, 0.28, 0.022, 0.044, 0.004);
    b.addLabelQuad(0.006, -0.020, 0.023, 0.24, 0.23);
  },

  // NES: 120x133mm with narrower bottom PCB connector lip + 5 top-left grip ridges
  nes_cart: (b) => {
    b.addExtrudedProfile([
      [-0.51, -0.665], [0.51, -0.665],
      [0.51, -0.52], [0.60, -0.52],
      [0.60, 0.665], [-0.60, 0.665],
      [-0.60, -0.52], [-0.51, -0.52]
    ], 0.170, 0.028);
    for (let r = 0; r < 5; r++) b.addBeveledBox(-0.34, 0.46 + r * 0.042, 0.045, 0.40, 0.018, 0.11, 0.005);
    b.addLabelQuad(0.14, -0.05, 0.090, 0.66, 1.02);
  },

  // SNES: 135x85mm with curved top shoulders & wide recessed lower label
  snes_cart: (b) => {
    const pts = [[-0.675, -0.425], [0.675, -0.425], [0.675, 0.24]];
    for (let i = 0; i <= 10; i++) {
      const t = i / 10;
      const x = 0.675 - t * 1.35;
      const y = 0.24 + 0.185 * Math.sin(Math.PI * t * 0.5 + Math.PI * 0.25);
      pts.push([x, Math.min(0.425, 0.24 + 0.185 * Math.pow(Math.sin(Math.PI * t), 0.45))]);
    }
    pts.push([-0.675, 0.24]);
    b.addExtrudedProfile(pts, 0.195, 0.032);
    b.addLabelQuad(0, -0.04, 0.102, 0.94, 0.54);
  },

  // N64: 115x74mm with smooth curved dome arch across top & side shoulder steps
  n64_cart: (b) => {
    const pts = [[-0.54, -0.37], [0.54, -0.37], [0.54, -0.10], [0.575, -0.06], [0.575, 0.16]];
    for (let i = 0; i <= 12; i++) {
      const t = i / 12;
      const x = 0.575 - t * 1.15;
      const y = 0.16 + 0.21 * Math.sin(Math.PI * t);
      pts.push([x, y]);
    }
    pts.push([-0.575, 0.16], [-0.575, -0.06], [-0.54, -0.10]);
    b.addExtrudedProfile(pts, 0.180, 0.032);
    b.addLabelQuad(0, -0.03, 0.094, 0.68, 0.44);
  },

  // Genesis / Mega Drive: 109x70mm with smooth curved top arch & bottom-left notch
  genesis_cart: (b) => {
    const pts = [[-0.50, -0.35], [0.545, -0.35], [0.545, 0.14]];
    for (let i = 0; i <= 12; i++) {
      const t = i / 12;
      const x = 0.545 - t * 1.09;
      const y = 0.14 + 0.21 * Math.sin(Math.PI * t);
      pts.push([x, y]);
    }
    pts.push([-0.545, 0.14], [-0.545, -0.26], [-0.50, -0.30]);
    b.addExtrudedProfile(pts, 0.170, 0.032);
    b.addLabelQuad(0, -0.02, 0.090, 0.72, 0.44);
  },

  // Neo Geo AES: 135x188mm chunky cartridge with top grip ribs
  neogeo_cart: (b) => {
    b.addExtrudedProfile([
      [-0.675, -0.94], [0.675, -0.94],
      [0.675, 0.94], [-0.675, 0.94]
    ], 0.320, 0.045);
    for (let r = 0; r < 3; r++) b.addBeveledBox(0, 0.72 + r * 0.055, 0.06, 1.18, 0.022, 0.24, 0.008);
    b.addLabelQuad(0, -0.06, 0.166, 1.05, 1.42);
  }
};

const outDir = path.join(process.cwd(), "assets", "meshes");
fs.mkdirSync(outDir, { recursive: true });
for (const [name, fn] of Object.entries(specs)) {
  const b = new ObjBuilder();
  fn(b);
  fs.writeFileSync(path.join(outDir, `${name}.obj`), b.toOBJ(name), "utf8");
  console.log(`Generated ${name}.obj (${b.shellTris.length + b.labelTris.length} tris)`);
}
