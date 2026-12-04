// Единственный источник правды по инструментам. Идентификаторы совпадают с
// ink::Tool на C++ — менять только синхронно с ink/document.h.

export const TOOL = Object.freeze({
  PEN: 0,
  HIGHLIGHTER: 1,
  ERASER: 2,
  SELECT: 3,
});

export const TOOL_META = Object.freeze({
  [TOOL.PEN]: {
    key: 'pen',
    label: 'Ручка',
    // Непрозрачные чернила: перекрытия отрезков не темнеют.
    opacity: 1,
  },
  [TOOL.HIGHLIGHTER]: {
    key: 'highlighter',
    label: 'Маркер',
    // Полупрозрачность живёт на элементе canvas, а не в цвете: штрих рисуется
    // один раз, поэтому самопересечения не дают тёмных пятен.
    opacity: 0.34,
  },
  [TOOL.ERASER]: {
    key: 'eraser',
    label: 'Ластик',
    opacity: 1,
  },
  [TOOL.SELECT]: {
    key: 'select',
    label: 'Выделение',
    opacity: 1,
  },
});

// \u041e\u0431\u0440\u0430\u0442\u043d\u0430\u044f \u043a\u0430\u0440\u0442\u0430 'pen'/'highlighter'/'eraser' -> \u0447\u0438\u0441\u043b\u043e\u0432\u043e\u0439 TOOL.*, \u043d\u0443\u0436\u043d\u0430 UI-\u0441\u043b\u043e\u044e,
// \u0447\u0442\u043e\u0431\u044b \u0445\u0440\u0430\u043d\u0438\u0442\u044c \u0441\u043e\u0441\u0442\u043e\u044f\u043d\u0438\u0435 \u043a\u0430\u043a \u0441\u0442\u0440\u043e\u043a\u0443 (\u0443\u0434\u043e\u0431\u043d\u043e \u0434\u043b\u044f data-\u0430\u0442\u0440\u0438\u0431\u0443\u0442\u043e\u0432) \u0438 \u043f\u0440\u0438 \u044d\u0442\u043e\u043c \u043e\u0442\u0434\u0430\u0432\u0430\u0442\u044c
// \u0432 \u044f\u0434\u0440\u043e id, \u0441\u043e\u0432\u043c\u0435\u0441\u0442\u0438\u043c\u044b\u0439 \u0441 ink::Tool.
const KEY_TO_TOOL = Object.freeze(
  Object.fromEntries(
    Object.entries(TOOL_META).map(([id, meta]) => [meta.key, Number(id)]),
  ),
);

export function toolIdByKey(key) {
  const id = KEY_TO_TOOL[key];
  if (id === undefined)
    throw new Error(`\u043d\u0435\u0438\u0437\u0432\u0435\u0441\u0442\u043d\u044b\u0439 \u0438\u043d\u0441\u0442\u0440\u0443\u043c\u0435\u043d\u0442: ${key}`);
  return id;
}

export const PEN_COLORS = Object.freeze([
  '#2e1c20', '#5a6472', '#8f4c56', '#e03a3a', '#f28c28',
  '#f2c744', '#3fa34d', '#2b7cd3', '#7b4bd6', '#e0459b',
]);

export const HIGHLIGHTER_COLORS = Object.freeze([
  '#ffe873', '#b7f0a0', '#a8d8ff', '#ffb8d9', '#ffd3a8',
]);

// Толщины в миллиметрах — так они и уходят в C++, без магических пикселей.
export const PEN_WIDTHS = Object.freeze([1.6, 2.8, 4.6, 7.0]);
export const HIGHLIGHTER_WIDTHS = Object.freeze([8, 12, 16, 20]);
export const ERASER_RADII = Object.freeze([6, 12, 20, 30]);
