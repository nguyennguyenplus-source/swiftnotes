import { DEMO_SHEETS } from '../data/handwritingPaths';
import { getLocale, getPack, onLocaleChange } from '../i18n/i18n';

export type StudioTool = 'pen' | 'pencil' | 'calligraphy' | 'highlighter' | 'laser' | 'eraser';
export type PaperKind = 'cornell' | 'math' | 'ruled' | 'isometric' | 'dots';
type InkBrush = 'pen' | 'pencil' | 'calligraphy' | 'highlighter';

interface InkPoint {
  x: number;
  y: number;
  p: number;
}

interface InkStroke {
  tool: InkBrush;
  color: string;
  width: number;
  isPencil: boolean;
  seed: number;
  points: InkPoint[];
  minX: number;
  minY: number;
  maxX: number;
  maxY: number;
}

interface LaserPoint {
  x: number;
  y: number;
  born: number;
}

interface SnapRing {
  x: number;
  y: number;
  r0: number;
  r1: number;
  born: number;
}

const CALLIGRAPHY_ANGLE = 0.6981317; // 40 degrees (matches crates/swiftnote-core/src/brush.rs)
const LASER_TTL_MS = 1080;
const DWELL_SNAP_MS = 380;
const DWELL_MOVE_TOL = 4.6;
const ERASER_RADIUS = 14.5;
const AUDIO_DEMO_MS = 3600;

const HIGHLIGHTER_COLORS = ['#FCE86B', '#67E8F9', '#F9A8D4'];

/** Exact mirror of crates/swiftnote-core/src/brush.rs Color::blackboard_mapped */
function blackboardMapped(hex: string): string {
  const clean = hex.replace('#', '');
  const r = parseInt(clean.slice(0, 2), 16);
  const g = parseInt(clean.slice(2, 4), 16);
  const b = parseInt(clean.slice(4, 6), 16);
  const chroma = Math.max(r, g, b) - Math.min(r, g, b);
  if (chroma <= 28) {
    const inv = (v: number) => Math.max(22, Math.min(244, Math.round(22 + (1 - v / 255) * (240 - 22))));
    return `rgb(${inv(r)}, ${inv(g)}, ${inv(b)})`;
  }
  const luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
  if (luma >= 115) return hex;
  const boost = Math.max(0, Math.min(0.58, (148 - luma) / Math.max(1, 255 - luma)));
  const lift = (v: number) => Math.max(0, Math.min(255, Math.round(v + (255 - v) * boost)));
  return `rgb(${lift(r)}, ${lift(g)}, ${lift(b)})`;
}

/** Cusp-preserving deadzone + velocity-Gaussian stabilizer (ported from stroke.rs). */
class StrokeSmoother {
  private anchor: { x: number; y: number } | null = null;
  private lastDir: { x: number; y: number } | null = null;
  private lastLive: InkPoint | null = null;
  private lastTime = 0;
  private window: Array<{ pt: InkPoint; v: number }> = [];
  private readonly deadzone = 0.4;
  private readonly maxWindow = 5;
  private readonly sigma = 0.55;

  reset(): void {
    this.anchor = null;
    this.lastDir = null;
    this.lastLive = null;
    this.lastTime = 0;
    this.window.length = 0;
  }

  push(raw: InkPoint, nowMs: number): InkPoint | null {
    if (!this.anchor) {
      this.anchor = { x: raw.x, y: raw.y };
      this.lastLive = raw;
      this.lastTime = nowMs;
      this.window.unshift({ pt: raw, v: 0 });
      return raw;
    }

    const dx = raw.x - this.anchor.x;
    const dy = raw.y - this.anchor.y;
    const dist = Math.hypot(dx, dy);
    if (dist < this.deadzone) return null;

    if (this.lastDir && this.lastLive && dx * this.lastDir.x + dy * this.lastDir.y < 0) {
      const tip = this.lastLive;
      this.window.length = 0;
      this.window.unshift({ pt: tip, v: 0 });
      this.anchor = { x: tip.x, y: tip.y };
      this.lastDir = { x: raw.x - tip.x, y: raw.y - tip.y };
      this.lastLive = raw;
      this.lastTime = nowMs;
      return tip;
    }

    const dt = Math.max(1, nowMs - this.lastTime);
    const v = dist / dt;
    this.lastDir = { x: dx, y: dy };
    this.lastLive = raw;
    this.lastTime = nowMs;

    const pull = Math.min(1, Math.max(0, (dist - this.deadzone) / dist));
    const pre: InkPoint = {
      x: this.anchor.x + dx * pull,
      y: this.anchor.y + dy * pull,
      p: raw.p,
    };
    this.anchor = { x: pre.x, y: pre.y };

    this.window.unshift({ pt: pre, v });
    if (this.window.length > this.maxWindow) this.window.pop();

    let wSum = 0;
    let sx = 0;
    let sy = 0;
    let sp = 0;
    let vAcc = 0;
    const denom = 2 * this.sigma * this.sigma;
    for (let i = 0; i < this.window.length; i++) {
      const sample = this.window[i];
      if (i > 0) vAcc += sample.v;
      const w = Math.exp(-(vAcc * vAcc) / denom);
      wSum += w;
      sx += sample.pt.x * w;
      sy += sample.pt.y * w;
      sp += sample.pt.p * w;
    }
    return { x: sx / wSum, y: sy / wSum, p: sp / wSum };
  }
}

function makeBounds(pts: InkPoint[], pad: number) {
  let minX = Infinity;
  let minY = Infinity;
  let maxX = -Infinity;
  let maxY = -Infinity;
  for (const pt of pts) {
    if (pt.x < minX) minX = pt.x;
    if (pt.y < minY) minY = pt.y;
    if (pt.x > maxX) maxX = pt.x;
    if (pt.y > maxY) maxY = pt.y;
  }
  return { minX: minX - pad, minY: minY - pad, maxX: maxX + pad, maxY: maxY + pad };
}

function catmullRomSample(pts: InkPoint[], step = 2.0): InkPoint[] {
  if (pts.length < 3) return pts;
  const out: InkPoint[] = [];
  const n = pts.length;
  for (let i = 0; i < n - 1; i++) {
    const p0 = pts[Math.max(0, i - 1)];
    const p1 = pts[i];
    const p2 = pts[i + 1];
    const p3 = pts[Math.min(n - 1, i + 2)];
    const segLen = Math.hypot(p2.x - p1.x, p2.y - p1.y);
    const steps = Math.max(1, Math.min(12, Math.ceil(segLen / step)));
    for (let s = 0; s < steps; s++) {
      const t = s / steps;
      const t2 = t * t;
      const t3 = t2 * t;
      out.push({
        x:
          0.5 *
          (2 * p1.x +
            (-p0.x + p2.x) * t +
            (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 +
            (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
        y:
          0.5 *
          (2 * p1.y +
            (-p0.y + p2.y) * t +
            (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 +
            (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3),
        p: p1.p + (p2.p - p1.p) * t,
      });
    }
  }
  out.push(pts[n - 1]);
  return out;
}

function effectiveHalfWidth(stroke: InkStroke, p: number, tx: number, ty: number): number {
  const baseR = stroke.width * 0.5;
  const sens = 0.68;
  const pc = Math.max(0.12, Math.min(1, p));
  const pressureScale = 1 - 0.7 * sens + 1.15 * sens * Math.pow(pc, 0.85);
  if (stroke.tool === 'calligraphy') {
    const nx = Math.cos(CALLIGRAPHY_ANGLE);
    const ny = Math.sin(CALLIGRAPHY_ANGLE);
    const len = Math.hypot(tx, ty) || 1;
    const cross = Math.abs((tx * ny - ty * nx) / len);
    const nibFactor = 0.26 + 0.86 * cross;
    return Math.max(0.55, baseR * 1.65 * pressureScale * nibFactor);
  }
  if (stroke.tool === 'pencil') {
    return Math.max(0.6, baseR * 1.05 * pressureScale);
  }
  return Math.max(0.55, baseR * (0.48 + 0.72 * pc));
}

function hash01(seed: number): number {
  const x = Math.sin(seed * 127.1 + 311.7) * 43758.5453123;
  return x - Math.floor(x);
}

function drawStroke(
  ctx: CanvasRenderingContext2D,
  stroke: InkStroke,
  blackboard: boolean,
  maxPoints?: number,
  overrideColor?: string
): void {
  const raw = maxPoints !== undefined ? stroke.points.slice(0, maxPoints) : stroke.points;
  if (raw.length === 0) return;

  if (stroke.tool === 'highlighter') {
    ctx.save();
    ctx.globalAlpha = blackboard ? 0.29 : 0.48;
    ctx.strokeStyle = stroke.color;
    ctx.lineWidth = stroke.width;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.beginPath();
    ctx.moveTo(raw[0].x, raw[0].y);
    for (let i = 1; i < raw.length; i++) ctx.lineTo(raw[i].x, raw[i].y);
    ctx.stroke();
    ctx.restore();
    return;
  }

  const pts = catmullRomSample(raw, 2.2);
  const inkFill = overrideColor ?? (blackboard ? blackboardMapped(stroke.color) : stroke.color);

  ctx.save();
  ctx.fillStyle = inkFill;

  if (stroke.tool === 'pencil') {
    ctx.globalAlpha = blackboard ? 0.78 : 0.72;
    ctx.strokeStyle = inkFill;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.lineWidth = Math.max(1.2, stroke.width * 0.92);
    ctx.beginPath();
    ctx.moveTo(pts[0].x, pts[0].y);
    for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
    ctx.stroke();

    ctx.globalAlpha = blackboard ? 0.32 : 0.28;
    for (let i = 0; i < pts.length; i += 2) {
      const r = effectiveHalfWidth(stroke, pts[i].p, 1, 0);
      const jx = (hash01(stroke.seed + i * 3.1) - 0.5) * r * 2.2;
      const jy = (hash01(stroke.seed + i * 7.3) - 0.5) * r * 2.2;
      const gs = 0.75 + hash01(stroke.seed + i * 1.9) * 0.9;
      ctx.fillRect(pts[i].x + jx, pts[i].y + jy, gs, gs);
    }
    ctx.restore();
    return;
  }

  if (pts.length === 1) {
    ctx.beginPath();
    ctx.arc(pts[0].x, pts[0].y, Math.max(0.9, stroke.width * 0.45), 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
    return;
  }

  const leftX: number[] = [];
  const leftY: number[] = [];
  const rightX: number[] = [];
  const rightY: number[] = [];
  const n = pts.length;

  for (let i = 0; i < n; i++) {
    const prev = pts[Math.max(0, i - 1)];
    const next = pts[Math.min(n - 1, i + 1)];
    const tx = next.x - prev.x;
    const ty = next.y - prev.y;
    const len = Math.hypot(tx, ty) || 1;
    const nx = -ty / len;
    const ny = tx / len;
    let r = effectiveHalfWidth(stroke, pts[i].p, tx, ty);
    if (i === 0 || i === n - 1) r *= 0.72;
    leftX.push(pts[i].x + nx * r);
    leftY.push(pts[i].y + ny * r);
    rightX.push(pts[i].x - nx * r);
    rightY.push(pts[i].y - ny * r);
  }

  ctx.beginPath();
  ctx.moveTo(leftX[0], leftY[0]);
  for (let i = 1; i < n; i++) ctx.lineTo(leftX[i], leftY[i]);
  for (let i = n - 1; i >= 0; i--) ctx.lineTo(rightX[i], rightY[i]);
  ctx.closePath();
  ctx.fill();

  const r0 = Math.max(0.55, effectiveHalfWidth(stroke, pts[0].p, pts[1].x - pts[0].x, pts[1].y - pts[0].y) * 0.72);
  ctx.beginPath();
  ctx.arc(pts[0].x, pts[0].y, r0, 0, Math.PI * 2);
  ctx.fill();
  const rE = Math.max(
    0.55,
    effectiveHalfWidth(stroke, pts[n - 1].p, pts[n - 1].x - pts[n - 2].x, pts[n - 1].y - pts[n - 2].y) * 0.72
  );
  ctx.beginPath();
  ctx.arc(pts[n - 1].x, pts[n - 1].y, rE, 0, Math.PI * 2);
  ctx.fill();
  ctx.restore();
}

function pointSegDistSq(px: number, py: number, ax: number, ay: number, bx: number, by: number): number {
  const vx = bx - ax;
  const vy = by - ay;
  const lenSq = vx * vx + vy * vy;
  if (lenSq < 1e-6) return (px - ax) ** 2 + (py - ay) ** 2;
  const t = Math.max(0, Math.min(1, ((px - ax) * vx + (py - ay) * vy) / lenSq));
  return (px - (ax + vx * t)) ** 2 + (py - (ay + vy * t)) ** 2;
}

function rdpSimplify(pts: InkPoint[], epsilon: number): InkPoint[] {
  if (pts.length <= 2) return pts;
  let maxDistSq = 0;
  let idx = 0;
  const a = pts[0];
  const b = pts[pts.length - 1];
  for (let i = 1; i < pts.length - 1; i++) {
    const dSq = pointSegDistSq(pts[i].x, pts[i].y, a.x, a.y, b.x, b.y);
    if (dSq > maxDistSq) {
      maxDistSq = dSq;
      idx = i;
    }
  }
  if (Math.sqrt(maxDistSq) > epsilon) {
    const left = rdpSimplify(pts.slice(0, idx + 1), epsilon);
    const right = rdpSimplify(pts.slice(idx), epsilon);
    return left.slice(0, -1).concat(right);
  }
  return [a, b];
}

function interpolateLine(a: InkPoint, b: InkPoint, p = 0.62): InkPoint[] {
  const dist = Math.hypot(b.x - a.x, b.y - a.y);
  const steps = Math.max(2, Math.min(48, Math.ceil(dist / 8)));
  const out: InkPoint[] = [];
  for (let i = 0; i <= steps; i++) {
    const t = i / steps;
    out.push({ x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t, p });
  }
  return out;
}

function interpolatePolyline(vertices: InkPoint[], closed: boolean, p = 0.62): InkPoint[] {
  const out: InkPoint[] = [];
  const count = closed ? vertices.length : vertices.length - 1;
  for (let i = 0; i < count; i++) {
    const seg = interpolateLine(vertices[i], vertices[(i + 1) % vertices.length], p);
    if (i > 0) seg.shift();
    out.push(...seg);
  }
  return out;
}

type SnapResult =
  | { kind: 'line' | 'rect' | 'triangle' | 'circle' | 'ellipse'; points: InkPoint[]; cx: number; cy: number; r: number }
  | null;

function recognizeHeldShape(pts: InkPoint[]): SnapResult {
  if (pts.length < 5) return null;
  let minX = Infinity;
  let minY = Infinity;
  let maxX = -Infinity;
  let maxY = -Infinity;
  let arcLen = 0;
  for (let i = 0; i < pts.length; i++) {
    const p = pts[i];
    if (p.x < minX) minX = p.x;
    if (p.y < minY) minY = p.y;
    if (p.x > maxX) maxX = p.x;
    if (p.y > maxY) maxY = p.y;
    if (i > 0) arcLen += Math.hypot(p.x - pts[i - 1].x, p.y - pts[i - 1].y);
  }
  const w = maxX - minX;
  const h = maxY - minY;
  const diag = Math.hypot(w, h);
  if (diag < 30 || arcLen < 36) return null;

  const first = pts[0];
  const last = pts[pts.length - 1];
  const chord = Math.hypot(last.x - first.x, last.y - first.y);
  const avgP = 0.64;

  if (chord > 28 && arcLen / chord < 1.15) {
    let maxDevSq = 0;
    for (const pt of pts) {
      const d = pointSegDistSq(pt.x, pt.y, first.x, first.y, last.x, last.y);
      if (d > maxDevSq) maxDevSq = d;
    }
    const tol = Math.max(6.5, chord * 0.07);
    if (maxDevSq <= tol * tol) {
      return {
        kind: 'line',
        points: interpolateLine(first, last, avgP),
        cx: (first.x + last.x) * 0.5,
        cy: (first.y + last.y) * 0.5,
        r: Math.min(80, chord * 0.35),
      };
    }
  }

  const closeDist = Math.hypot(last.x - first.x, last.y - first.y);
  if (closeDist > Math.max(36, diag * 0.36) || w < 18 || h < 18) return null;

  const cx = (minX + maxX) * 0.5;
  const cy = (minY + maxY) * 0.5;
  const rx = w * 0.5;
  const ry = h * 0.5;

  let rectErr = 0;
  let hitTop = false;
  let hitBot = false;
  let hitLeft = false;
  let hitRight = false;
  const sideTol = Math.max(12, diag * 0.14);
  for (const pt of pts) {
    const dx = Math.min(Math.abs(pt.x - minX), Math.abs(pt.x - maxX));
    const dy = Math.min(Math.abs(pt.y - minY), Math.abs(pt.y - maxY));
    rectErr += Math.min(dx, dy);
    if (Math.abs(pt.y - minY) <= sideTol && Math.abs(pt.x - cx) < rx * 0.65) hitTop = true;
    if (Math.abs(pt.y - maxY) <= sideTol && Math.abs(pt.x - cx) < rx * 0.65) hitBot = true;
    if (Math.abs(pt.x - minX) <= sideTol && Math.abs(pt.y - cy) < ry * 0.65) hitLeft = true;
    if (Math.abs(pt.x - maxX) <= sideTol && Math.abs(pt.y - cy) < ry * 0.65) hitRight = true;
  }
  rectErr /= pts.length * diag;

  let ellipseErr = 0;
  for (const pt of pts) {
    const nx = (pt.x - cx) / rx;
    const ny = (pt.y - cy) / ry;
    ellipseErr += Math.abs(Math.hypot(nx, ny) - 1);
  }
  ellipseErr /= pts.length;

  const simplified = rdpSimplify(pts, Math.max(10, diag * 0.085));
  const corners =
    simplified.length >= 2 &&
    Math.hypot(simplified[0].x - simplified[simplified.length - 1].x, simplified[0].y - simplified[simplified.length - 1].y) < diag * 0.25
      ? simplified.slice(0, -1)
      : simplified;

  if (corners.length === 3 && rectErr > 0.065) {
    return {
      kind: 'triangle',
      points: interpolatePolyline(corners, true, avgP),
      cx,
      cy,
      r: Math.max(w, h) * 0.55,
    };
  }

  if (hitTop && hitBot && hitLeft && hitRight && rectErr < 0.075 && rectErr < ellipseErr * 1.15) {
    const verts: InkPoint[] = [
      { x: minX, y: minY, p: avgP },
      { x: maxX, y: minY, p: avgP },
      { x: maxX, y: maxY, p: avgP },
      { x: minX, y: maxY, p: avgP },
    ];
    return { kind: 'rect', points: interpolatePolyline(verts, true, avgP), cx, cy, r: Math.max(w, h) * 0.55 };
  }

  if (ellipseErr < 0.26) {
    const isCircle = Math.min(rx, ry) / Math.max(rx, ry) >= 0.72;
    const outRx = isCircle ? (rx + ry) * 0.5 : rx;
    const outRy = isCircle ? (rx + ry) * 0.5 : ry;
    const segs = 48;
    const outPts: InkPoint[] = [];
    for (let i = 0; i <= segs; i++) {
      const ang = (i / segs) * Math.PI * 2;
      outPts.push({ x: cx + Math.cos(ang) * outRx, y: cy + Math.sin(ang) * outRy, p: avgP });
    }
    return { kind: isCircle ? 'circle' : 'ellipse', points: outPts, cx, cy, r: Math.max(outRx, outRy) };
  }

  return null;
}

function splitStrokeByEraser(stroke: InkStroke, ex: number, ey: number, radius: number): InkStroke[] {
  if (
    ex < stroke.minX - radius ||
    ex > stroke.maxX + radius ||
    ey < stroke.minY - radius ||
    ey > stroke.maxY + radius
  ) {
    return [stroke];
  }
  const r2 = radius * radius;
  const segments: InkPoint[][] = [];
  let cur: InkPoint[] = [];
  let anyHit = false;

  for (let i = 0; i < stroke.points.length; i++) {
    const pt = stroke.points[i];
    const hit = (pt.x - ex) ** 2 + (pt.y - ey) ** 2 <= r2;
    if (hit) {
      anyHit = true;
      if (cur.length >= 2) segments.push(cur);
      cur = [];
    } else {
      cur.push(pt);
    }
  }
  if (!anyHit) return [stroke];
  if (cur.length >= 2) segments.push(cur);

  const pad = stroke.tool === 'highlighter' ? 14 : 5;
  return segments.map((pts, idx) => ({
    ...stroke,
    seed: stroke.seed + idx * 17.3,
    points: pts,
    ...makeBounds(pts, pad),
  }));
}

export function initInkBench(): () => void {
  const wrap = document.getElementById('ink-bench-wrap');
  const canvas = document.getElementById('ink-bench-canvas') as HTMLCanvasElement | null;
  if (!wrap || !canvas) return () => {};
  const ctx = canvas.getContext('2d');
  if (!ctx) return () => {};

  // Offscreen Dry Layer Cache (< 0.2ms blit during active drawing!)
  const dryCanvas = document.createElement('canvas');
  const dryCtx = dryCanvas.getContext('2d');
  if (!dryCtx) return () => {};

  const statStrokes = document.getElementById('stat-strokes');
  const statPaper = document.getElementById('stat-paper');
  const statMode = document.getElementById('stat-mode');
  const hintEl = document.getElementById('bench-hint');
  const toastEl = document.getElementById('bench-toast');
  const bbBtn = document.getElementById('bench-bb-btn') as HTMLButtonElement | null;
  const audioDemoBtn = document.getElementById('bench-audio-demo-btn') as HTMLButtonElement | null;
  const hlSwatches = document.getElementById('bench-hl-swatches');
  const penSwatches = document.getElementById('bench-pen-swatches');
  const shapeToggle = document.getElementById('bench-shape-toggle') as HTMLButtonElement | null;
  const pencilOnlyToggle = document.getElementById('bench-pencil-only') as HTMLButtonElement | null;

  const smoother = new StrokeSmoother();
  let width = 900;
  let height = 460;
  let dpr = 1;

  let activeTool: StudioTool = 'pen';
  let activeColor = '#141518';
  let activeHlColor = HIGHLIGHTER_COLORS[0];
  let activeWidth = 3.0;
  let paperKind: PaperKind = 'cornell';
  let blackboard = false;
  let holdToShape = true;
  let pencilOnlyErase = false;

  let strokes: InkStroke[] = [];
  let undoStack: InkStroke[][] = [];
  let redoStack: InkStroke[][] = [];
  let activeStroke: InkStroke | null = null;
  let strokeSnapshotTaken = false;

  let drawing = false;
  let userHasDrawn = false;
  let playedWelcome = false;
  let replayRaf = 0;
  let wetRaf = 0;
  let audioRaf = 0;
  let audioHighlightIdx = -1;

  let lastRawTime = 0;
  let lastRawPt: InkPoint | null = null;
  let emaPressure = 0.56;
  let cursorPos: { x: number; y: number } | null = null;
  let dwellTimer = 0;
  let dwellAnchor: { x: number; y: number } | null = null;
  let shapeSnappedCurrent = false;
  let toastTimer = 0;

  let laserTrail: LaserPoint[] = [];
  let snapRings: SnapRing[] = [];
  let fxRaf = 0;

  const cloneStrokes = (list: InkStroke[]): InkStroke[] =>
    list.map((s) => ({ ...s, points: s.points.map((p) => ({ ...p })) }));

  const pushUndoSnapshot = () => {
    undoStack.push(cloneStrokes(strokes));
    if (undoStack.length > 40) undoStack.shift();
    redoStack.length = 0;
  };

  const showToast = (msg: string) => {
    if (!toastEl) return;
    toastEl.textContent = msg;
    toastEl.classList.add('is-visible');
    window.clearTimeout(toastTimer);
    toastTimer = window.setTimeout(() => toastEl.classList.remove('is-visible'), 2100);
  };

  const updateHint = () => {
    if (!hintEl) return;
    const b = getPack().bench;
    if (activeTool === 'laser') hintEl.textContent = b.hintLaser;
    else if (activeTool === 'highlighter') hintEl.textContent = b.hintHighlight;
    else if (activeTool === 'eraser') hintEl.textContent = b.hintEraser;
    else if (holdToShape) hintEl.textContent = b.hintShape;
    else hintEl.textContent = b.hintDefault;
  };

  const updateUI = () => {
    const pack = getPack();
    if (statStrokes) statStrokes.textContent = String(strokes.length);
    if (statPaper) statPaper.textContent = pack.bench.paperLabels[paperKind];
    if (statMode) statMode.textContent = blackboard ? pack.bench.modeDark : pack.bench.modeLight;
    if (bbBtn) {
      bbBtn.textContent = blackboard ? pack.bench.paperBtn : pack.bench.blackboardBtn;
      bbBtn.classList.toggle('is-active', blackboard);
      bbBtn.setAttribute('aria-pressed', blackboard ? 'true' : 'false');
    }
    if (audioDemoBtn) {
      const playing = audioRaf !== 0;
      audioDemoBtn.textContent = playing ? pack.bench.audioDemoPlaying : pack.bench.audioDemoBtn;
      audioDemoBtn.classList.toggle('is-active', playing);
    }
    if (shapeToggle) {
      shapeToggle.classList.toggle('is-active', holdToShape);
      shapeToggle.setAttribute('aria-pressed', holdToShape ? 'true' : 'false');
    }
    if (pencilOnlyToggle) {
      pencilOnlyToggle.classList.toggle('is-active', pencilOnlyErase);
      pencilOnlyToggle.setAttribute('aria-pressed', pencilOnlyErase ? 'true' : 'false');
    }
    if (hlSwatches && penSwatches) {
      const showHl = activeTool === 'highlighter';
      hlSwatches.hidden = !showHl;
      penSwatches.hidden = showHl;
    }
    wrap.classList.toggle('is-blackboard', blackboard);
    wrap.classList.toggle('is-laser', activeTool === 'laser');
    wrap.classList.toggle('is-eraser', activeTool === 'eraser');
    updateHint();
  };

  const drawPaper = (targetCtx: CanvasRenderingContext2D) => {
    const minor = blackboard ? 'rgba(236, 239, 244, 0.07)' : 'rgba(20, 21, 24, 0.06)';
    const strong = blackboard ? 'rgba(236, 239, 244, 0.14)' : 'rgba(20, 21, 24, 0.12)';
    const marginRed = blackboard ? 'rgba(255, 107, 107, 0.28)' : 'rgba(201, 42, 42, 0.24)';

    if (paperKind === 'math') {
      const s = 28;
      targetCtx.strokeStyle = minor;
      targetCtx.lineWidth = 1;
      targetCtx.beginPath();
      for (let x = s; x < width; x += s) {
        targetCtx.moveTo(x + 0.5, 0);
        targetCtx.lineTo(x + 0.5, height);
      }
      for (let y = s; y < height; y += s) {
        targetCtx.moveTo(0, y + 0.5);
        targetCtx.lineTo(width, y + 0.5);
      }
      targetCtx.stroke();
    } else if (paperKind === 'ruled') {
      const s = 32;
      targetCtx.strokeStyle = minor;
      targetCtx.lineWidth = 1;
      targetCtx.beginPath();
      for (let y = s + 12; y < height; y += s) {
        targetCtx.moveTo(0, y + 0.5);
        targetCtx.lineTo(width, y + 0.5);
      }
      targetCtx.stroke();
      targetCtx.strokeStyle = marginRed;
      targetCtx.beginPath();
      targetCtx.moveTo(64.5, 0);
      targetCtx.lineTo(64.5, height);
      targetCtx.stroke();
    } else if (paperKind === 'cornell') {
      const cueX = Math.max(130, Math.min(220, Math.round(width * 0.23)));
      const headY = 86;
      targetCtx.strokeStyle = minor;
      targetCtx.lineWidth = 1;
      targetCtx.beginPath();
      for (let y = headY + 34; y < height; y += 32) {
        targetCtx.moveTo(0, y + 0.5);
        targetCtx.lineTo(width, y + 0.5);
      }
      targetCtx.stroke();

      targetCtx.strokeStyle = strong;
      targetCtx.lineWidth = 1.2;
      targetCtx.beginPath();
      targetCtx.moveTo(0, headY + 0.5);
      targetCtx.lineTo(width, headY + 0.5);
      targetCtx.stroke();

      targetCtx.strokeStyle = marginRed;
      targetCtx.lineWidth = 1.2;
      targetCtx.beginPath();
      targetCtx.moveTo(cueX + 0.5, headY);
      targetCtx.lineTo(cueX + 0.5, height);
      targetCtx.stroke();
    } else if (paperKind === 'isometric') {
      const step = 36;
      const dx = step * Math.cos(Math.PI / 6);
      const dy = step * 0.5;
      targetCtx.strokeStyle = minor;
      targetCtx.lineWidth = 1;
      targetCtx.beginPath();
      for (let x = 0; x <= width + dx; x += dx) {
        targetCtx.moveTo(x + 0.5, 0);
        targetCtx.lineTo(x + 0.5, height);
      }
      const span = Math.ceil((width + height) / dx) * dx;
      for (let x = -span; x <= width + span; x += dx) {
        targetCtx.moveTo(x, 0);
        targetCtx.lineTo(x + height * (dx / dy), height);
        targetCtx.moveTo(x, 0);
        targetCtx.lineTo(x - height * (dx / dy), height);
      }
      targetCtx.stroke();
    } else {
      const s = 26;
      targetCtx.fillStyle = blackboard ? 'rgba(236, 239, 244, 0.16)' : 'rgba(20, 21, 24, 0.16)';
      for (let y = s; y < height; y += s) {
        for (let x = s; x < width; x += s) {
          targetCtx.fillRect(x - 0.9, y - 0.9, 1.8, 1.8);
        }
      }
    }
  };

  /** Bakes paper + all committed dry strokes to the offscreen cache. */
  const bakeDryLayer = () => {
    dryCtx.setTransform(dpr, 0, 0, dpr, 0, 0);
    dryCtx.clearRect(0, 0, width, height);
    drawPaper(dryCtx);

    for (let i = 0; i < strokes.length; i++) {
      if (strokes[i].tool === 'highlighter') {
        drawStroke(dryCtx, strokes[i], blackboard);
      }
    }
    for (let i = 0; i < strokes.length; i++) {
      if (strokes[i].tool !== 'highlighter') {
        drawStroke(dryCtx, strokes[i], blackboard);
      }
    }
  };

  /** Fast composite pass (< 0.2ms blit + active wet stroke + cursor nib ring). */
  const compositeWetFrame = () => {
    const now = performance.now();
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, width, height);

    if (dryCanvas.width > 0 && dryCanvas.height > 0) {
      ctx.drawImage(dryCanvas, 0, 0, width, height);
    }

    // Audio-sync playback highlight sweep
    if (audioHighlightIdx >= 0 && audioHighlightIdx < strokes.length) {
      const syncColor = blackboard ? '#52adff' : '#0055c2';
      for (let i = Math.max(0, audioHighlightIdx - 4); i <= audioHighlightIdx; i++) {
        if (strokes[i].tool !== 'highlighter') {
          drawStroke(ctx, strokes[i], blackboard, undefined, syncColor);
        }
      }
    }

    if (activeStroke) {
      drawStroke(ctx, activeStroke, blackboard);
      // Zero-lag wet nib preview segment from last smoothed sample to raw pointer
      if (lastRawPt && activeStroke.points.length > 0 && activeStroke.tool !== 'highlighter') {
        const tail = activeStroke.points[activeStroke.points.length - 1];
        if (Math.hypot(lastRawPt.x - tail.x, lastRawPt.y - tail.y) > 0.8) {
          ctx.save();
          ctx.strokeStyle = blackboard ? blackboardMapped(activeStroke.color) : activeStroke.color;
          ctx.lineWidth = Math.max(1.2, activeStroke.width * 0.65);
          ctx.lineCap = 'round';
          ctx.beginPath();
          ctx.moveTo(tail.x, tail.y);
          ctx.lineTo(lastRawPt.x, lastRawPt.y);
          ctx.stroke();
          ctx.restore();
        }
      }
    }

    // Transient Hold-to-Shape confirmation pulse rings
    snapRings = snapRings.filter((ring) => now - ring.born < 480);
    for (const ring of snapRings) {
      const t = (now - ring.born) / 480;
      const eased = 1 - Math.pow(1 - t, 3);
      const r = ring.r0 + (ring.r1 - ring.r0) * eased;
      ctx.save();
      ctx.globalAlpha = (1 - t) * 0.65;
      ctx.strokeStyle = blackboard ? '#52adff' : '#0055c2';
      ctx.lineWidth = 2.2;
      ctx.beginPath();
      ctx.arc(ring.x, ring.y, r, 0, Math.PI * 2);
      ctx.stroke();
      ctx.restore();
    }

    // Transient Teacher Laser Pointer trail
    laserTrail = laserTrail.filter((pt) => now - pt.born < LASER_TTL_MS);
    if (laserTrail.length > 0) {
      ctx.save();
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      for (let i = 1; i < laserTrail.length; i++) {
        const a = laserTrail[i - 1];
        const b = laserTrail[i];
        if (b.born - a.born > 140) continue;
        const life = Math.max(0, 1 - (now - b.born) / LASER_TTL_MS);
        ctx.strokeStyle = `rgba(255, 59, 48, ${life * 0.55})`;
        ctx.lineWidth = 4 + life * 11;
        ctx.beginPath();
        ctx.moveTo(a.x, a.y);
        ctx.lineTo(b.x, b.y);
        ctx.stroke();

        ctx.strokeStyle = `rgba(255, 255, 255, ${life * 0.9})`;
        ctx.lineWidth = 1.6 + life * 2.2;
        ctx.beginPath();
        ctx.moveTo(a.x, a.y);
        ctx.lineTo(b.x, b.y);
        ctx.stroke();
      }
      const head = laserTrail[laserTrail.length - 1];
      const headLife = Math.max(0, 1 - (now - head.born) / LASER_TTL_MS);
      if (headLife > 0.05) {
        const g = ctx.createRadialGradient(head.x, head.y, 1, head.x, head.y, 18 * headLife + 4);
        g.addColorStop(0, `rgba(255, 255, 255, ${headLife})`);
        g.addColorStop(0.35, `rgba(255, 59, 48, ${headLife * 0.85})`);
        g.addColorStop(1, 'rgba(255, 59, 48, 0)');
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.arc(head.x, head.y, 20 * headLife + 4, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.restore();
    }

    // Subtle tool cursor ring (eraser radius / laser head / active nib)
    if (cursorPos && activeTool !== 'laser') {
      ctx.save();
      if (activeTool === 'eraser') {
        ctx.strokeStyle = blackboard ? 'rgba(241, 243, 247, 0.72)' : 'rgba(18, 21, 28, 0.55)';
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.arc(cursorPos.x, cursorPos.y, ERASER_RADIUS, 0, Math.PI * 2);
        ctx.stroke();
      } else {
        ctx.strokeStyle = blackboard ? 'rgba(82, 173, 255, 0.7)' : 'rgba(0, 85, 194, 0.55)';
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        ctx.arc(cursorPos.x, cursorPos.y, Math.max(3.5, activeWidth * 0.85), 0, Math.PI * 2);
        ctx.stroke();
      }
      ctx.restore();
    }
  };

  const scheduleWetFrame = () => {
    if (wetRaf) return;
    wetRaf = requestAnimationFrame(() => {
      wetRaf = 0;
      compositeWetFrame();
    });
  };

  const ensureFxLoop = () => {
    if (fxRaf) return;
    const step = () => {
      compositeWetFrame();
      if (laserTrail.length > 0 || snapRings.length > 0) {
        fxRaf = requestAnimationFrame(step);
      } else {
        fxRaf = 0;
      }
    };
    fxRaf = requestAnimationFrame(step);
  };

  const buildWelcomeStrokes = (): InkStroke[] => {
    const loc = getLocale();
    const sheet = DEMO_SHEETS[loc];
    const padX = Math.max(16, Math.min(36, width * 0.04));
    const scale = Math.min(1.12, (width - padX * 2) / sheet.width, (height - 32) / sheet.height);
    const offsetX = Math.max(padX, (width - sheet.width * scale) * 0.5);
    const offsetY = Math.max(16, (height - sheet.height * scale) * 0.48);

    return sheet.strokes.map((s, idx) => {
      const pts: InkPoint[] = s.points.map(([x, y, p]) => ({
        x: offsetX + x * scale,
        y: offsetY + y * scale,
        p,
      }));
      const pad = s.tool === 'highlighter' ? 14 : 5;
      return {
        tool: s.tool,
        color: s.color,
        width: s.width * scale,
        isPencil: false,
        seed: idx * 13.7,
        points: pts,
        ...makeBounds(pts, pad),
      };
    });
  };

  const stopReplay = () => {
    if (replayRaf) {
      cancelAnimationFrame(replayRaf);
      replayRaf = 0;
    }
  };

  const stopAudioDemo = () => {
    if (audioRaf) {
      cancelAnimationFrame(audioRaf);
      audioRaf = 0;
    }
    audioHighlightIdx = -1;
    updateUI();
  };

  const playWelcomeAnimation = () => {
    stopReplay();
    stopAudioDemo();
    strokes = buildWelcomeStrokes();
    bakeDryLayer();
    updateUI();

    const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
    if (reduced) {
      compositeWetFrame();
      return;
    }

    const total = strokes.length;
    const startMs = performance.now();
    const durationMs = 1250;

    const tick = (now: number) => {
      const progress = Math.min(1, (now - startMs) / durationMs);
      const eased = 1 - Math.pow(1 - progress, 2.0);
      const f = eased * total;
      const curIdx = Math.min(total - 1, Math.floor(f));
      const frac = f - curIdx;
      const curPts = Math.max(1, Math.ceil(frac * (strokes[curIdx]?.points.length || 1)));

      if (progress >= 1) {
        compositeWetFrame();
        replayRaf = 0;
        return;
      }

      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, width, height);
      drawPaper(ctx);
      for (let i = 0; i <= curIdx; i++) {
        if (strokes[i].tool === 'highlighter') {
          drawStroke(ctx, strokes[i], blackboard, i === curIdx ? curPts : undefined);
        }
      }
      for (let i = 0; i <= curIdx; i++) {
        if (strokes[i].tool !== 'highlighter') {
          drawStroke(ctx, strokes[i], blackboard, i === curIdx ? curPts : undefined);
        }
      }
      replayRaf = requestAnimationFrame(tick);
    };
    replayRaf = requestAnimationFrame(tick);
  };

  const startAudioDemo = () => {
    stopReplay();
    if (audioRaf) {
      stopAudioDemo();
      compositeWetFrame();
      return;
    }
    if (strokes.length === 0) return;

    const startMs = performance.now();
    const tick = (now: number) => {
      const progress = Math.min(1, (now - startMs) / AUDIO_DEMO_MS);
      audioHighlightIdx = Math.min(strokes.length - 1, Math.floor(progress * strokes.length));
      compositeWetFrame();
      if (progress < 1) {
        audioRaf = requestAnimationFrame(tick);
      } else {
        audioRaf = 0;
        audioHighlightIdx = -1;
        compositeWetFrame();
        updateUI();
      }
    };
    audioRaf = requestAnimationFrame(tick);
    updateUI();
  };

  const clearDwell = () => {
    if (dwellTimer) {
      window.clearTimeout(dwellTimer);
      dwellTimer = 0;
    }
  };

  const scheduleDwellSnap = () => {
    clearDwell();
    if (!holdToShape || !activeStroke || activeStroke.tool === 'highlighter' || shapeSnappedCurrent) return;
    dwellTimer = window.setTimeout(() => {
      if (!drawing || !activeStroke || shapeSnappedCurrent) return;
      const res = recognizeHeldShape(activeStroke.points);
      if (!res) return;
      activeStroke.points = res.points;
      Object.assign(activeStroke, makeBounds(res.points, 6));
      shapeSnappedCurrent = true;
      snapRings.push({ x: res.cx, y: res.cy, r0: res.r * 0.65, r1: res.r * 1.25, born: performance.now() });
      showToast(getPack().bench.snapToast[res.kind]);
      ensureFxLoop();
    }, DWELL_SNAP_MS);
  };

  const resize = () => {
    const rect = wrap.getBoundingClientRect();
    dpr = Math.min(2, window.devicePixelRatio || 1);
    width = Math.max(280, rect.width);
    height = Math.max(320, rect.height);
    canvas.width = Math.round(width * dpr);
    canvas.height = Math.round(height * dpr);
    dryCanvas.width = canvas.width;
    dryCanvas.height = canvas.height;
    if (!userHasDrawn && strokes.length === 0) {
      strokes = buildWelcomeStrokes();
    }
    bakeDryLayer();
    compositeWetFrame();
    updateUI();
  };

  const toLocal = (e: PointerEvent): InkPoint => {
    const rect = canvas.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    const now = performance.now();
    let p = e.pointerType === 'pen' && e.pressure > 0 ? e.pressure : emaPressure;
    if (e.pointerType !== 'pen' && lastRawPt && lastRawTime > 0) {
      const dist = Math.hypot(x - lastRawPt.x, y - lastRawPt.y);
      const dt = Math.max(4, now - lastRawTime);
      const speed = dist / dt;
      const targetP = Math.max(0.32, Math.min(0.84, 0.78 - speed * 0.2));
      emaPressure = emaPressure * 0.82 + targetP * 0.18;
      p = emaPressure;
    } else if (e.pointerType === 'pen' && e.pressure > 0) {
      emaPressure = e.pressure;
    }
    lastRawPt = { x, y, p };
    lastRawTime = now;
    cursorPos = { x, y };
    return { x, y, p };
  };

  const eraseAt = (x: number, y: number) => {
    let changed = false;
    const next: InkStroke[] = [];
    for (const s of strokes) {
      if (pencilOnlyErase && !s.isPencil) {
        next.push(s);
        continue;
      }
      const pieces = splitStrokeByEraser(s, x, y, s.tool === 'highlighter' ? ERASER_RADIUS + 5 : ERASER_RADIUS);
      if (pieces.length !== 1 || pieces[0] !== s) {
        if (!strokeSnapshotTaken) {
          pushUndoSnapshot();
          strokeSnapshotTaken = true;
        }
        changed = true;
      }
      next.push(...pieces);
    }
    if (changed) {
      strokes = next;
      userHasDrawn = true;
      bakeDryLayer();
      scheduleWetFrame();
      updateUI();
    }
  };

  const onPointerDown = (e: PointerEvent) => {
    if (e.button !== 0 && e.pointerType === 'mouse') return;
    stopReplay();
    stopAudioDemo();
    canvas.setPointerCapture(e.pointerId);
    drawing = true;
    lastRawPt = null;
    lastRawTime = 0;
    emaPressure = 0.56;
    strokeSnapshotTaken = false;
    shapeSnappedCurrent = false;
    smoother.reset();

    const pt = toLocal(e);

    if (activeTool === 'laser') {
      laserTrail.push({ x: pt.x, y: pt.y, born: performance.now() });
      ensureFxLoop();
      return;
    }

    if (activeTool === 'eraser') {
      eraseAt(pt.x, pt.y);
      scheduleWetFrame();
      return;
    }

    userHasDrawn = true;
    const smoothed = smoother.push(pt, performance.now()) ?? pt;
    const isHl = activeTool === 'highlighter';
    const isPencil = activeTool === 'pencil';
    activeStroke = {
      tool: activeTool,
      color: isHl ? activeHlColor : activeColor,
      width: isHl ? 24 : isPencil ? activeWidth * 1.05 : activeTool === 'calligraphy' ? activeWidth * 1.2 : activeWidth,
      isPencil,
      seed: Math.random() * 1000,
      points: [smoothed],
      minX: smoothed.x,
      minY: smoothed.y,
      maxX: smoothed.x,
      maxY: smoothed.y,
    };
    dwellAnchor = { x: pt.x, y: pt.y };
    scheduleDwellSnap();
    scheduleWetFrame();
    updateUI();
  };

  const onPointerMove = (e: PointerEvent) => {
    if (!drawing) {
      const rect = canvas.getBoundingClientRect();
      cursorPos = { x: e.clientX - rect.left, y: e.clientY - rect.top };
      scheduleWetFrame();
      return;
    }
    const events = typeof e.getCoalescedEvents === 'function' ? e.getCoalescedEvents() : [e];
    const now = performance.now();

    for (const ev of events) {
      const pt = toLocal(ev);
      if (activeTool === 'laser') {
        laserTrail.push({ x: pt.x, y: pt.y, born: performance.now() });
        ensureFxLoop();
        continue;
      }
      if (activeTool === 'eraser') {
        eraseAt(pt.x, pt.y);
        continue;
      }
      if (activeStroke) {
        if (shapeSnappedCurrent) continue;
        if (dwellAnchor && Math.hypot(pt.x - dwellAnchor.x, pt.y - dwellAnchor.y) > DWELL_MOVE_TOL) {
          dwellAnchor = { x: pt.x, y: pt.y };
          scheduleDwellSnap();
        }
        const out = activeStroke.tool === 'highlighter' ? pt : smoother.push(pt, now);
        if (out) {
          const last = activeStroke.points[activeStroke.points.length - 1];
          if (!last || Math.hypot(out.x - last.x, out.y - last.y) >= 1.1) {
            activeStroke.points.push(out);
          }
        }
      }
    }
    if (activeStroke || activeTool === 'eraser') scheduleWetFrame();
  };

  const onPointerLeave = () => {
    cursorPos = null;
    if (!drawing) scheduleWetFrame();
  };

  const finishStroke = () => {
    if (!drawing) return;
    drawing = false;
    clearDwell();
    dwellAnchor = null;
    if (activeStroke && activeStroke.points.length > 0) {
      pushUndoSnapshot();
      const pad = activeStroke.tool === 'highlighter' ? 14 : 6;
      Object.assign(activeStroke, makeBounds(activeStroke.points, pad));
      strokes.push(activeStroke);
      activeStroke = null;
      bakeDryLayer();
      compositeWetFrame();
      updateUI();
    }
    lastRawPt = null;
  };

  const selectTool = (t: StudioTool) => {
    activeTool = t;
    document.querySelectorAll<HTMLButtonElement>('[data-bench-tool]').forEach((b) => {
      const on = b.dataset.benchTool === t;
      b.classList.toggle('is-active', on);
      b.setAttribute('aria-pressed', on ? 'true' : 'false');
    });
    updateUI();
    scheduleWetFrame();
  };

  const onUndo = () => {
    stopReplay();
    stopAudioDemo();
    if (undoStack.length === 0) return;
    redoStack.push(cloneStrokes(strokes));
    strokes = undoStack.pop()!;
    bakeDryLayer();
    compositeWetFrame();
    updateUI();
  };

  const onRedo = () => {
    stopReplay();
    stopAudioDemo();
    if (redoStack.length === 0) return;
    undoStack.push(cloneStrokes(strokes));
    strokes = redoStack.pop()!;
    bakeDryLayer();
    compositeWetFrame();
    updateUI();
  };

  const onClear = () => {
    stopReplay();
    stopAudioDemo();
    if (strokes.length > 0) pushUndoSnapshot();
    strokes = [];
    userHasDrawn = true;
    bakeDryLayer();
    compositeWetFrame();
    updateUI();
  };

  const onReplay = () => {
    userHasDrawn = false;
    playWelcomeAnimation();
  };

  const onToggleBb = () => {
    blackboard = !blackboard;
    bakeDryLayer();
    compositeWetFrame();
    updateUI();
  };

  document.querySelectorAll<HTMLButtonElement>('[data-bench-tool]').forEach((btn) => {
    btn.addEventListener('click', () => selectTool(btn.dataset.benchTool as StudioTool));
  });

  document.querySelectorAll<HTMLButtonElement>('[data-bench-color]').forEach((dot) => {
    dot.addEventListener('click', () => {
      activeColor = dot.dataset.benchColor || '#141518';
      if (activeTool === 'highlighter' || activeTool === 'eraser' || activeTool === 'laser') {
        selectTool('pen');
      }
      document.querySelectorAll<HTMLButtonElement>('[data-bench-color]').forEach((d) => {
        const on = d === dot;
        d.classList.toggle('is-active', on);
        d.setAttribute('aria-pressed', on ? 'true' : 'false');
      });
    });
  });

  document.querySelectorAll<HTMLButtonElement>('[data-hl-color]').forEach((dot) => {
    dot.addEventListener('click', () => {
      activeHlColor = dot.dataset.hlColor || HIGHLIGHTER_COLORS[0];
      selectTool('highlighter');
      document.querySelectorAll<HTMLButtonElement>('[data-hl-color]').forEach((d) => {
        const on = d === dot;
        d.classList.toggle('is-active', on);
        d.setAttribute('aria-pressed', on ? 'true' : 'false');
      });
    });
  });

  document.querySelectorAll<HTMLButtonElement>('[data-bench-width]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const w = parseFloat(btn.dataset.benchWidth || '3.0');
      if (Number.isFinite(w)) activeWidth = w;
      document.querySelectorAll<HTMLButtonElement>('[data-bench-width]').forEach((b) => {
        const on = b === btn;
        b.classList.toggle('is-active', on);
        b.setAttribute('aria-pressed', on ? 'true' : 'false');
      });
    });
  });

  document.querySelectorAll<HTMLButtonElement>('[data-paper-kind]').forEach((btn) => {
    btn.addEventListener('click', () => {
      paperKind = btn.dataset.paperKind as PaperKind;
      document.querySelectorAll<HTMLButtonElement>('[data-paper-kind]').forEach((b) => {
        const on = b === btn;
        b.classList.toggle('is-active', on);
        b.setAttribute('aria-pressed', on ? 'true' : 'false');
      });
      bakeDryLayer();
      compositeWetFrame();
      updateUI();
    });
  });

  document.querySelectorAll<HTMLButtonElement>('[data-bench-prompt]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const id = btn.dataset.benchPrompt;
      if (id === 'shape') {
        holdToShape = true;
        selectTool('pen');
      } else if (id === 'highlight') {
        selectTool('highlighter');
      } else if (id === 'laser') {
        selectTool('laser');
      } else if (id === 'blackboard') {
        onToggleBb();
      }
    });
  });

  shapeToggle?.addEventListener('click', () => {
    holdToShape = !holdToShape;
    updateUI();
  });
  pencilOnlyToggle?.addEventListener('click', () => {
    pencilOnlyErase = !pencilOnlyErase;
    updateUI();
  });
  document.getElementById('bench-undo-btn')?.addEventListener('click', onUndo);
  document.getElementById('bench-redo-btn')?.addEventListener('click', onRedo);
  document.getElementById('bench-clear-btn')?.addEventListener('click', onClear);
  document.getElementById('bench-replay-btn')?.addEventListener('click', onReplay);
  audioDemoBtn?.addEventListener('click', startAudioDemo);
  bbBtn?.addEventListener('click', onToggleBb);

  const onKeyDown = (e: KeyboardEvent) => {
    const t = e.target as HTMLElement | null;
    if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.isContentEditable)) return;
    const rect = wrap.getBoundingClientRect();
    const visible = rect.top < window.innerHeight && rect.bottom > 0;
    if (!visible) return;
    if ((e.key === 'b' || e.key === 'B') && !e.ctrlKey && !e.metaKey && !e.altKey) {
      onToggleBb();
    } else if (e.ctrlKey && !e.shiftKey && e.key.toLowerCase() === 'z') {
      e.preventDefault();
      onUndo();
    } else if ((e.ctrlKey && e.key.toLowerCase() === 'y') || (e.ctrlKey && e.shiftKey && e.key.toLowerCase() === 'z')) {
      e.preventDefault();
      onRedo();
    }
  };

  canvas.addEventListener('pointerdown', onPointerDown);
  canvas.addEventListener('pointermove', onPointerMove);
  canvas.addEventListener('pointerleave', onPointerLeave);
  canvas.addEventListener('pointerup', finishStroke);
  canvas.addEventListener('pointercancel', finishStroke);
  window.addEventListener('resize', resize);
  window.addEventListener('keydown', onKeyDown);

  const io = new IntersectionObserver(
    (entries) => {
      if (entries.some((en) => en.isIntersecting) && !playedWelcome && !userHasDrawn) {
        playedWelcome = true;
        playWelcomeAnimation();
      }
    },
    { threshold: 0.2 }
  );
  io.observe(wrap);

  const offLocale = onLocaleChange(() => {
    if (!userHasDrawn) {
      strokes = buildWelcomeStrokes();
      bakeDryLayer();
      compositeWetFrame();
    }
    updateUI();
  });

  resize();

  return () => {
    stopReplay();
    stopAudioDemo();
    clearDwell();
    if (wetRaf) cancelAnimationFrame(wetRaf);
    if (fxRaf) cancelAnimationFrame(fxRaf);
    io.disconnect();
    offLocale();
    canvas.removeEventListener('pointerdown', onPointerDown);
    canvas.removeEventListener('pointermove', onPointerMove);
    canvas.removeEventListener('pointerleave', onPointerLeave);
    canvas.removeEventListener('pointerup', finishStroke);
    canvas.removeEventListener('pointercancel', finishStroke);
    window.removeEventListener('resize', resize);
    window.removeEventListener('keydown', onKeyDown);
  };
}
