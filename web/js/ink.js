// Кодек точек и геометрия штриха. Никакого DOM и никакого IPC — чистые функции,
// чтобы это можно было покрыть тестами без браузера.

import { TOOL, TOOL_META } from './tools.js';
// Кодек на проводе — ровно один на всё приложение: web/js/codec.js, зеркало
// src/ink/codec.cpp. Здесь остаётся только домен: мм ⇄ 0.1 мм и зажим
// диапазонов. Вторая, «своя» реализация кодека в этом файле означала, что
// тесты гоняли один код, а работал другой.
import { decodePointsBase64, encodePointsBase64, tryDecodePointsBase64 } from './codec.js';

// Размер документа в единицах 0.1 мм: ровно A4 (210×297 мм).
export const DOC_W = 2100;
export const DOC_H = 2970;

const TAU = Math.PI * 2;

const clampU16 = (value) => Math.max(0, Math.min(0xFFFF, Math.round(value)));
const clampI8 = (value) => Math.max(-128, Math.min(127, Math.round(value)));

export function encodePoints(points) {
  const wire = new Array(points.length);
  for (let i = 0; i < points.length; i++) {
    const point = points[i];
    wire[i] = {
      x: clampU16(point.x * 10),
      y: clampU16(point.y * 10),
      pressure: Math.max(0, Math.min(1024, Math.round(point.pressure || 0))),
      tiltX: clampI8(point.tiltX || 0),
      tiltY: clampI8(point.tiltY || 0),
    };
  }
  return encodePointsBase64(wire);
}

export function decodePoints(text) {
  if (!text) return [];
  return decodePointsBase64(text).map((point) => ({
    x: point.x / 10,
    y: point.y / 10,
    pressure: point.pressure,
    tiltX: point.tiltX,
    tiltY: point.tiltY,
  }));
}

// Битая полезная нагрузка не должна ронять загрузку страницы: повреждённый
// штрих отбрасывается, остальные рисуются.
export function tryDecodePoints(text) {
  if (!text) return [];
  const points = tryDecodePointsBase64(text);
  if (!points) return null;
  return points.map((point) => ({
    x: point.x / 10,
    y: point.y / 10,
    pressure: point.pressure,
    tiltX: point.tiltX,
    tiltY: point.tiltY,
  }));
}

// ------------------------------------------------------------ модель штриха

export function makeStroke(points, color, widthMm, tool) {
  return { points, color, widthMm, tool, hidden: false, _path: null, _pathScale: 0 };
}

export function strokeFromBridge(raw) {
  const points = tryDecodePoints(raw?.points);
  if (!points) return null;
  return makeStroke(points, raw.color, Number(raw.width), Number(raw.tool));
}

export function strokeOpacity(tool) {
  return TOOL_META[tool]?.opacity ?? 1;
}

// Ширина в единицах 0.1 мм: давление сжимает штрих, наклон пера расширяет
// (фломастер ложится плашмя). У маркера оба эффекта приглушены — он широкий.
function widthAt(point, widthUnits, tool) {
  const pressure = Math.max(0, Math.min(1, (point.pressure ?? 1024) / 1024));
  const tilt = Math.min(1, Math.hypot(point.tiltX || 0, point.tiltY || 0) / 60);
  const isHighlighter = tool === TOOL.HIGHLIGHTER;
  const pressureGain = isHighlighter ? 0.45 : 0.7;
  const tiltGain = isHighlighter ? 0.12 : 0.9;
  return widthUnits * (1 - pressureGain + pressureGain * pressure) * (1 + tiltGain * tilt);
}

export function radiusAt(point, widthUnits, tool, scale) {
  return Math.max(0.35, (widthAt(point, widthUnits, tool) * scale) / 2);
}

// Сегмент как «капсула»: трапеция между торцами плюс круг в концевой точке.
// Круги убирают щели в стыках, из-за которых сглаженный контур «рассыпается».
export function appendCapsule(path, a, b, ra, rb) {
  const dx = b.x - a.x;
  const dy = b.y - a.y;

  if (Math.hypot(dx, dy) < 0.01) {
    path.moveTo(a.x + ra, a.y);
    path.arc(a.x, a.y, ra, 0, TAU);
    return;
  }

  const normal = Math.atan2(dy, dx) + Math.PI / 2;
  const nx = Math.cos(normal);
  const ny = Math.sin(normal);

  path.moveTo(a.x + nx * ra, a.y + ny * ra);
  path.lineTo(b.x + nx * rb, b.y + ny * rb);
  path.arc(b.x, b.y, rb, normal, normal - Math.PI, true);
  path.lineTo(a.x - nx * ra, a.y - ny * ra);
  path.arc(a.x, a.y, ra, normal + Math.PI, normal, true);
  path.closePath();

  path.moveTo(b.x + rb, b.y);
  path.arc(b.x, b.y, rb, 0, TAU);
}

export function dotPath(point, r) {
  const path = new Path2D();
  path.moveTo(point.x + r, point.y);
  path.arc(point.x, point.y, r, 0, TAU);
  return path;
}

// Path2D кэшируется на штрихе: перерисовка N штрихов не должна каждый раз
// заново строить тысячи сегментов. Кэш привязан к масштабу — при ресайзе
// буфера он инвалидируется.
export function buildStrokePath(stroke, scale) {
  if (stroke._path && stroke._pathScale === scale)
    return stroke._path;

  const units = stroke.widthMm * 10;
  const points = stroke.points;
  const path = new Path2D();

  if (points.length === 1) {
    path.addPath(dotPath(points[0], radiusAt(points[0], units, stroke.tool, scale)));
  } else {
    for (let i = 1; i < points.length; i++) {
      appendCapsule(
        path,
        points[i - 1], points[i],
        radiusAt(points[i - 1], units, stroke.tool, scale),
        radiusAt(points[i], units, stroke.tool, scale),
      );
    }
  }

  stroke._path = path;
  stroke._pathScale = scale;
  return path;
}

export function paintStroke(ctx, stroke, scale) {
  if (stroke.hidden || stroke.points.length === 0)
    return;
  ctx.save();
  ctx.globalAlpha = strokeOpacity(stroke.tool);
  ctx.fillStyle = stroke.color;
  ctx.fill(buildStrokePath(stroke, scale));
  ctx.restore();
}
