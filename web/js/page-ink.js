// Интерактивный слой одной страницы.
//
// Горячий путь (перо → canvas) целиком в JS; C++ получает одно событие на штрих
// по pointerup. Поэтому задержка QWebChannel не влияет на плавность линии.
// Два canvas: `ink` с подтверждёнными штрихами и `wet` с текущим, который
// дорисовывается инкрементально — длинный штрих не стоит O(n²).

import {
  DOC_H, DOC_W, appendCapsule, dotPath, encodePoints, paintStroke, radiusAt,
  strokeFromBridge, strokeOpacity,
} from './ink.js';
import { TOOL } from './tools.js';

const MIN_STEP = 2.2;        // децимация: ~0.22 мм между точками
const PALM_GUARD_MS = 700;   // игнор касаний сразу после пера
const MIN_BACKING = 1240;
const MAX_BACKING = 2480;
const TAU = Math.PI * 2;

export function createPageInk({ pageIndex, host, bridge, getTool, onStatus, onHistoryChange }) {
  const inkCanvas = document.createElement('canvas');
  const wetCanvas = document.createElement('canvas');
  inkCanvas.className = 'layer ink';
  wetCanvas.className = 'layer wet';
  host.append(inkCanvas, wetCanvas);

  const inkCtx = inkCanvas.getContext('2d', { alpha: true, desynchronized: true });
  const wetCtx = wetCanvas.getContext('2d', { alpha: true, desynchronized: true });

  let strokes = [];
  let scale = 1;
  let backingWidth = 0;
  let active = null;
  let lastPenAt = 0;
  let destroyed = false;
  let redrawQueued = false;

  // ------------------------------------------------------------- геометрия

  function layout() {
    const cssWidth = Math.round(host.getBoundingClientRect().width);
    if (cssWidth <= 0)
      return;

    const dpr = window.devicePixelRatio || 1;
    // Буфер с запасом ×1.25 к физическим пикселям: тонкие линии и текст должны
    // читаться, но без 4K-буфера на каждую страницу карусели.
    const target = Math.max(MIN_BACKING, Math.min(MAX_BACKING, Math.round(cssWidth * dpr * 1.25)));
    if (target === backingWidth)
      return;

    backingWidth = target;
    const backingHeight = Math.round((backingWidth * DOC_H) / DOC_W);
    for (const canvas of [inkCanvas, wetCanvas]) {
      canvas.width = backingWidth;
      canvas.height = backingHeight;
    }
    scale = backingWidth / DOC_W;
    redraw();
  }

  function redraw() {
    if (redrawQueued || destroyed)
      return;
    redrawQueued = true;
    requestAnimationFrame(() => {
      redrawQueued = false;
      if (destroyed)
        return;
      inkCtx.setTransform(1, 0, 0, 1, 0, 0);
      inkCtx.clearRect(0, 0, inkCanvas.width, inkCanvas.height);
      for (const stroke of strokes)
        paintStroke(inkCtx, stroke, scale);
    });
  }

  function clearWet() {
    wetCtx.setTransform(1, 0, 0, 1, 0, 0);
    wetCtx.clearRect(0, 0, wetCanvas.width, wetCanvas.height);
  }

  function toDocUnits(event) {
    const rect = inkCanvas.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0)
      return { x: 0, y: 0 };
    return {
      x: ((event.clientX - rect.left) / rect.width) * DOC_W,
      y: ((event.clientY - rect.top) / rect.height) * DOC_H,
    };
  }

  // ------------------------------------------------------------------ ввод

  function makePoint(event) {
    const { x, y } = toDocUnits(event);
    const isPen = event.pointerType === 'pen';
    return {
      x,
      y,
      // Мышь и палец «жмут» на максимум, иначе штрих утоньшается до 30 %.
      pressure: isPen ? Math.max(0, Math.min(1, event.pressure)) * 1024 : 1024,
      tiltX: isPen ? (event.tiltX || 0) : 0,
      tiltY: isPen ? (event.tiltY || 0) : 0,
    };
  }

  function isPenEraser(event) {
    // Кнопка 5 / бит 32 в buttons — ластик на обратной стороне стилуса.
    return event.pointerType === 'pen' && (event.button === 5 || (event.buttons & 32) === 32);
  }

  function beginStroke(event, tool) {
    const point = makePoint(event);
    active = {
      kind: tool === TOOL.ERASER ? 'erase' : 'draw',
      pointerId: event.pointerId,
      tool,
      color: getTool().color,
      widthMm: getTool().widthMm,
      radiusMm: getTool().eraserMm,
      points: [point],
      eraserPath: [point],
    };

    clearWet();
    if (active.kind === 'draw') {
      wetCanvas.style.opacity = String(strokeOpacity(tool));
      drawWetTail(0);
    } else {
      drawEraserCursor(point);
    }
  }

  // Инкрементальная дорисовка: только сегменты, появившиеся с прошлого события.
  function drawWetTail(fromIndex) {
    const units = active.widthMm * 10;
    const points = active.points;

    wetCtx.save();
    wetCtx.globalAlpha = 1;   // прозрачность маркера задаёт opacity элемента
    wetCtx.fillStyle = active.color;

    if (points.length === 1) {
      wetCtx.fill(dotPath(points[0], radiusAt(points[0], units, active.tool, scale)));
    } else {
      for (let i = Math.max(fromIndex, 1); i < points.length; i++) {
        const path = new Path2D();
        appendCapsule(
          path, points[i - 1], points[i],
          radiusAt(points[i - 1], units, active.tool, scale),
          radiusAt(points[i], units, active.tool, scale),
        );
        wetCtx.fill(path);
      }
    }
    wetCtx.restore();
  }

  function drawEraserCursor(point) {
    clearWet();
    const radius = active.radiusMm * 10 * scale;
    wetCtx.save();
    wetCtx.setLineDash([Math.max(3, radius * 0.35), Math.max(3, radius * 0.25)]);
    wetCtx.lineWidth = Math.max(1.5, scale * 1.5);
    wetCtx.strokeStyle = '#2e1c20';
    wetCtx.beginPath();
    wetCtx.arc(point.x, point.y, radius, 0, TAU);
    wetCtx.stroke();
    wetCtx.restore();
  }

  function pushPoint(event) {
    const point = makePoint(event);

    if (active.kind === 'erase') {
      active.eraserPath.push(point);
      drawEraserCursor(point);
      erasePreview(point);
      return;
    }

    const previous = active.points[active.points.length - 1];
    if (Math.hypot(point.x - previous.x, point.y - previous.y) < MIN_STEP)
      return;   // мелкий шаг не виден, но раздувает штрих

    active.points.push(point);
    drawWetTail(active.points.length - 2);
  }

  function onPointerDown(event) {
    if (destroyed || active)
      return;
    if (event.pointerType === 'mouse' && event.button !== 0)
      return;
    if (event.pointerType === 'touch' && performance.now() - lastPenAt < PALM_GUARD_MS)
      return;   // ладонь на доске не рисует
    if (event.pointerType === 'pen')
      lastPenAt = performance.now();

    const tool = isPenEraser(event) ? TOOL.ERASER : getTool().tool;
    host.setPointerCapture?.(event.pointerId);
    beginStroke(event, tool);
    event.preventDefault();
  }

  function onPointerMove(event) {
    if (!active || event.pointerId !== active.pointerId)
      return;

    // getCoalescedEvents отдаёт все точки, накопленные между кадрами: на 240 Гц
    // это разница между рваной и гладкой линией.
    const batch = event.getCoalescedEvents ? event.getCoalescedEvents() : null;
    if (batch && batch.length) {
      for (const coalesced of batch)
        pushPoint(coalesced);
    } else {
      pushPoint(event);
    }
    event.preventDefault();
  }

  async function onPointerUp(event) {
    if (!active || event.pointerId !== active.pointerId)
      return;

    const finished = active;
    active = null;
    host.releasePointerCapture?.(event.pointerId);
    event.preventDefault();
    clearWet();

    if (finished.kind === 'erase')
      await commitErase(finished);
    else
      await commitDraw(finished);
  }

  function onPointerCancel(event) {
    if (!active || event.pointerId !== active.pointerId)
      return;
    active = null;
    clearWet();
    redraw();
  }

  // -------------------------------------------------------------- фиксация

  async function commitDraw(finished) {
    const points = finished.points;
    if (points.length === 0) {
      redraw();
      return;
    }

    try {
      const response = await bridge.call('commitStroke', pageIndex, encodePoints(points),
        finished.color, finished.widthMm, finished.tool);

      if (!response?.ok) {
        onStatus(response?.error || 'штрих отклонён', 'err');
        return;
      }

      // Авторитетная версия — из C++: рисуем ровно её, а не локальную копию.
      const stroke = strokeFromBridge(response.stroke);
      if (!stroke) {
        onStatus('C++ вернул штрих с некорректным кодеком', 'err');
        return;
      }
      strokes.push(stroke);
      redraw();
      onHistoryChange?.(true, false);
    } catch (error) {
      onStatus(`штрих не сохранён: ${error.message}`, 'err');
      redraw();
    }
  }

  async function commitErase(finished) {
    try {
      const response = await bridge.call('eraseStrokes', pageIndex,
        encodePoints(finished.eraserPath), finished.radiusMm);

      if (!response?.ok)
        onStatus(response?.error || 'стирание отклонено', 'err');
      else if (response.removed > 0)
        onHistoryChange?.(true, false);
    } catch (error) {
      onStatus(`стирание не удалось: ${error.message}`, 'err');
    }
    await load();   // снимаем локальную предсказанную маску
  }

  // Локальное предсказание стирания: интерфейс не должен ждать подтверждения из
  // C++. Истина всё равно приходит из load() по pointerup.
  function erasePreview(point) {
    const radius = active.radiusMm * 10;
    let dirty = false;

    for (const stroke of strokes) {
      if (stroke.hidden || !strokeHit(stroke, point, radius))
        continue;
      stroke.hidden = true;
      dirty = true;
    }
    if (dirty)
      redraw();
  }

  function strokeHit(stroke, point, radius) {
    const reach = radius + Math.max(1, (stroke.widthMm * 10) / 2);
    const reach2 = reach * reach;
    for (const candidate of stroke.points) {
      const dx = candidate.x - point.x;
      const dy = candidate.y - point.y;
      if (dx * dx + dy * dy <= reach2)
        return true;
    }
    return false;
  }

  // ------------------------------------------------------------- публичное

  async function load() {
    try {
      const response = await bridge.call('requestStrokes', pageIndex);
      if (!response?.ok) {
        onStatus(response?.error || 'страница недоступна', 'err');
        return;
      }
      // Повреждённые штрихи отбрасываются, страница остаётся читаемой.
      const decoded = Array.isArray(response.strokes) ? response.strokes.map(strokeFromBridge) : [];
      strokes = decoded.filter(Boolean);
      if (strokes.length !== decoded.length)
        onStatus(`\u043f\u0440\u043e\u043f\u0443\u0449\u0435\u043d\u043e \u043f\u043e\u0432\u0440\u0435\u0436\u0434\u0451\u043d\u043d\u044b\u0445 \u0448\u0442\u0440\u0438\u0445\u043e\u0432: ${decoded.length - strokes.length}`, 'warn');
      redraw();
      onHistoryChange?.(Boolean(response.canUndo), Boolean(response.canRedo));
    } catch (error) {
      onStatus(`не удалось прочитать страницу: ${error.message}`, 'err');
    }
  }

  async function applyHistory(method) {
    try {
      const response = await bridge.call(method, pageIndex);
      if (!response?.ok) {
        onStatus(response?.error || 'история недоступна', 'err');
        return false;
      }
      onHistoryChange?.(response.canUndo, response.canRedo);
      return Boolean(response.changed);
    } catch (error) {
      onStatus(`${method}: ${error.message}`, 'err');
      return false;
    }
  }

  const listeners = { passive: false };
  host.addEventListener('pointerdown', onPointerDown, listeners);
  host.addEventListener('pointermove', onPointerMove, listeners);
  host.addEventListener('pointerup', onPointerUp, listeners);
  host.addEventListener('pointercancel', onPointerCancel, listeners);

  const observer = new ResizeObserver(layout);
  observer.observe(host);
  layout();

  return {
    pageIndex,
    load,
    async undo() { if (await applyHistory('undo')) await load(); },
    async redo() { if (await applyHistory('redo')) await load(); },
    destroy() {
      destroyed = true;
      observer.disconnect();
      host.removeEventListener('pointerdown', onPointerDown);
      host.removeEventListener('pointermove', onPointerMove);
      host.removeEventListener('pointerup', onPointerUp);
      host.removeEventListener('pointercancel', onPointerCancel);
      inkCanvas.remove();
      wetCanvas.remove();
    },
  };
}
