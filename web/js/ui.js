// UI-слой: состояние инструмента, палитра, статус, справка.
// Никакой работы с документом — только DOM и то, каким инструментом рисуют.

import {
  ERASER_RADII, HIGHLIGHTER_COLORS, HIGHLIGHTER_WIDTHS, PEN_COLORS, PEN_WIDTHS,
  TOOL, TOOL_META, toolIdByKey,
} from './tools.js';

function el(tag, className) {
  const node = document.createElement(tag);
  if (className)
    node.className = className;
  return node;
}

export function createToolState() {
  const state = {
    key: 'pen',
    pen: { color: PEN_COLORS[0], widthMm: PEN_WIDTHS[1] },
    highlighter: { color: HIGHLIGHTER_COLORS[0], widthMm: HIGHLIGHTER_WIDTHS[1] },
    eraserMm: ERASER_RADII[1],
  };

  // Ровно то, что чернильный слой читает один раз — на старте штриха.
  state.resolve = () => {
    const tool = toolIdByKey(state.key);
    if (tool === TOOL.ERASER)
      return { tool, color: '#2e1c20', widthMm: 0, eraserMm: state.eraserMm };
    if (tool === TOOL.SELECT)
      return { tool, color: '#2e1c20', widthMm: 0, eraserMm: 0 };
    const spec = state[state.key];
    return { tool, color: spec.color, widthMm: spec.widthMm, eraserMm: state.eraserMm };
  };

  return state;
}

export function bindRail(rail, state, onChange) {
  const buttons = Array.from(rail.querySelectorAll('[data-tool]'));

  function sync() {
    for (const button of buttons)
      button.setAttribute('aria-pressed', String(button.dataset.tool === state.key));
  }

  rail.addEventListener('click', (event) => {
    const button = event.target.closest('[data-tool]');
    if (!button || button.dataset.tool === state.key)
      return;
    state.key = button.dataset.tool;
    sync();
    onChange();
  });

  sync();

  return {
    select(key) {
      if (state.key === key || !buttons.some((button) => button.dataset.tool === key))
        return;
      state.key = key;
      sync();
      onChange();
    },
  };
}

function palette(colors, current, onPick) {
  const grid = el('div', 'palette');
  for (const color of colors) {
    const swatch = el('button', 'swatch');
    swatch.type = 'button';
    swatch.style.background = color;
    swatch.title = color;
    swatch.setAttribute('aria-pressed', String(color === current));
    swatch.addEventListener('click', () => onPick(color));
    grid.append(swatch);
  }
  return grid;
}

function widthRow(values, current, unitLabel, onPick) {
  const row = el('div', 'widths');
  for (const value of values) {
    const button = el('button', 'width-btn');
    button.type = 'button';
    button.title = `${value} ${unitLabel}`;
    button.setAttribute('aria-pressed', String(value === current));

    const dot = el('i');
    const diameter = Math.max(3, Math.round(value * (unitLabel === 'мм' ? 2.2 : 1.4)));
    dot.style.width = `${diameter}px`;
    dot.style.height = `${diameter}px`;
    button.append(dot);

    button.addEventListener('click', () => onPick(value));
    row.append(button);
  }
  return row;
}

function section(title, content, note) {
  const wrapper = el('div', 'opt-section');
  const heading = el('div', 'opt-title');
  heading.textContent = title;
  wrapper.append(heading, content);
  if (note) {
    const hint = el('div', 'opt-note');
    hint.textContent = note;
    wrapper.append(hint);
  }
  return wrapper;
}

// Панель параметров перестраивается целиком: вариантов мало, а точечная
// инвалидация легко расходится с состоянием.
export function renderOptions(container, state, onChange) {
  container.replaceChildren();

  if (state.key === 'eraser') {
    container.append(section('Размер', widthRow(ERASER_RADII, state.eraserMm, 'мм', (value) => {
      state.eraserMm = value;
      onChange();
    }), 'Стирает штрих целиком, а не участок.'));
  } else if (state.key === 'select') {
    const hint = el('div', 'opt-note');
    hint.textContent = 'Тяните рамку для выделения. Затем тяните выделение, чтобы сдвинуть. Delete — удалить.';
    container.append(section('Выделение', hint));
  } else {
    const isHighlighter = state.key === 'highlighter';
    const spec = isHighlighter ? state.highlighter : state.pen;
    const colors = isHighlighter ? HIGHLIGHTER_COLORS : PEN_COLORS;
    const widths = isHighlighter ? HIGHLIGHTER_WIDTHS : PEN_WIDTHS;

    container.append(section('Цвет', palette(colors, spec.color, (color) => {
      spec.color = color;
      onChange();
    })));

    container.append(section('Толщина', widthRow(widths, spec.widthMm, 'мм', (value) => {
      spec.widthMm = value;
      onChange();
    }), isHighlighter ? 'Полупрозрачный слой под текстом.' : null));
  }

  const active = el('div', 'opt-note');
  active.textContent = `Активно: ${TOOL_META[toolIdByKey(state.key)].label}`;
  container.append(active);
}

export function setStatus(node, text, kind = '') {
  node.textContent = text;
  if (kind)
    node.dataset.kind = kind;
  else
    delete node.dataset.kind;
}

export function bindHelp({ overlay, openButton, closeButton }) {
  const open = () => {
    overlay.hidden = false;
  };
  const close = () => {
    overlay.hidden = true;
  };

  openButton.addEventListener('click', open);
  closeButton.addEventListener('click', close);
  overlay.addEventListener('click', (event) => {
    if (event.target === overlay)
      close();
  });

  return {
    open,
    close,
    toggle() {
      if (overlay.hidden) open();
      else close();
    },
    get isOpen() {
      return !overlay.hidden;
    },
  };
}
