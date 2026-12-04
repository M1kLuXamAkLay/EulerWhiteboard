// Сборка приложения: мост → карусель → чернильные слои → горячие клавиши.
// Здесь только композиция; вся логика — в специализированных модулях.

import { connectBridge } from './bridge.js';
import { createCarousel } from './carousel.js';
import { createPageInk } from './page-ink.js';
import { bindHelp, bindRail, createToolState, renderOptions, setStatus } from './ui.js';
import { ERASER_RADII, HIGHLIGHTER_WIDTHS, PEN_WIDTHS } from './tools.js';
import { createLayersPanel } from './layers.js';

const dom = {
  viewport: document.getElementById('viewport'),
  track: document.getElementById('track'),
  rail: document.getElementById('toolrail'),
  options: document.getElementById('options'),
  thumbs: document.getElementById('thumbs'),
  pager: document.getElementById('pager'),
  status: document.getElementById('status'),
  docName: document.getElementById('doc-name'),
  undo: document.getElementById('btn-undo'),
  redo: document.getElementById('btn-redo'),
  save: document.getElementById('btn-save'),
  open: document.getElementById('btn-open'),
  pagePrev: document.getElementById('page-prev'),
  pageNext: document.getElementById('page-next'),
  pageAdd: document.getElementById('page-add'),
  pageDel: document.getElementById('page-del'),
  help: document.getElementById('help'),
  helpOpen: document.getElementById('btn-help'),
  helpClose: document.getElementById('help-close'),
  layersPanel: document.getElementById('layers-panel'),
  layersList: document.getElementById('layers-list'),
  layersAdd: document.getElementById('layers-add'),
  layersRemove: document.getElementById('layers-remove'),
  layersClose: document.getElementById('layers-close'),
  layersBtn: document.getElementById('btn-layers'),
  exportBtn: document.getElementById('btn-export'),
  themeBtn: document.getElementById('btn-theme'),
};

const WHEEL_LOCK_MS = 260;

function fail(error) {
  document.documentElement.removeAttribute('data-booting');
  const box = document.getElementById('boot-error');
  const text = document.getElementById('boot-error-text');
  if (box && text) {
    text.textContent = String(error?.stack || error?.message || error);
    box.hidden = false;
  }
  console.error(error);
}

async function main() {
  const bridge = await connectBridge();
  const state = createToolState();

  const layers = new Map();
  let current = 0;
  let wheelLockedUntil = 0;

  const status = (text, kind = '') => setStatus(dom.status, text, kind);
  const getTool = () => state.resolve();

  const carousel = createCarousel({ viewport: dom.viewport, track: dom.track });

  // ------------------------------------------------------------ хром окна

  function refreshChrome() {
    dom.docName.textContent = bridge.prop('displayName', 'Без имени');
    dom.docName.dataset.dirty = String(Boolean(bridge.prop('dirty', false)));
  }

  function setHistory(canUndo, canRedo) {
    dom.undo.disabled = !canUndo;
    dom.redo.disabled = !canRedo;
  }

  function renderThumbs() {
    const fragment = document.createDocumentFragment();
    for (let i = 0; i < carousel.count; i++) {
      const chip = document.createElement('button');
      chip.type = 'button';
      chip.className = 'thumb';
      chip.textContent = String(i + 1);
      chip.setAttribute('role', 'tab');
      chip.setAttribute('aria-selected', String(i === current));
      chip.title = `Страница ${i + 1}`;
      chip.addEventListener('click', () => activate(i));
      fragment.append(chip);
    }
    dom.thumbs.replaceChildren(fragment);
    dom.pager.textContent = `${current + 1} / ${carousel.count}`;
  }

  // ------------------------------------------------------------- страницы

  function destroyLayers() {
    for (const layer of layers.values())
      layer.destroy();
    layers.clear();
  }

  function ensureLayer(index) {
    if (index < 0 || index >= carousel.count)
      return null;
    if (layers.has(index))
      return layers.get(index);

    const host = carousel.slots[index];
    if (!host)
      return null;

    const layer = createPageInk({
      pageIndex: index,
      host,
      bridge,
      getTool,
      onStatus: status,
      onHistoryChange: (canUndo, canRedo) => {
        if (index === current)
          setHistory(canUndo, canRedo);
      },
    });

    layers.set(index, layer);
    layer.load();
    return layer;
  }

  function activate(index, { instant = false } = {}) {
    current = Math.max(0, Math.min(carousel.count - 1, index));
    carousel.goTo(current, { instant });
    renderThumbs();
    setHistory(false, false);
    ensureLayer(current);
    // Соседи прогреваются заранее: переключение не должно ждать чтения штрихов.
    ensureLayer(current + 1);
    ensureLayer(current - 1);
  }

  function rebuild() {
    destroyLayers();
    carousel.build(bridge.prop('pageCount', 1));
    activate(Math.min(current, carousel.count - 1), { instant: true });
    refreshChrome();
  }

  // -------------------------------------------------------------- действия

  async function undo() {
    await layers.get(current)?.undo();
  }

  async function redo() {
    await layers.get(current)?.redo();
  }

  async function save() {
    const response = await bridge.callModal('save');
    if (response?.cancelled)
      return status('Сохранение отменено');
    if (!response?.ok)
      return status(response?.error || 'не удалось сохранить', 'err');
    status(`Сохранено: ${bridge.prop('displayName', '')}`, 'ok');
    refreshChrome();
  }

  async function openDocument() {
    const response = await bridge.callModal('openDocument');
    if (response?.cancelled)
      return status('Открытие отменено');
    if (!response?.ok)
      return status(response?.error || 'не удалось открыть', 'err');
    return status(`Открыто: ${bridge.prop('displayName', '')}`, 'ok');
  }

  async function addPage() {
    const response = await bridge.call('addPage');
    if (!response?.ok)
      return status('не удалось добавить страницу', 'err');
    activate(response.pageCount - 1);
    return status(`Страница ${response.pageCount}`, 'ok');
  }

  async function removePage() {
    if (carousel.count <= 1)
      return status('Последнюю страницу удалить нельзя', 'err');

    const response = await bridge.call('removePage', current);
    if (!response?.ok)
      return status('не удалось удалить страницу', 'err');
    activate(Math.min(current, response.pageCount - 1));
    return status(`Осталось страниц: ${response.pageCount}`);
  }

  async function exportSvg() {
    const response = await bridge.call('exportSvg', current);
    if (!response?.ok)
      return status(response?.error || 'не удалось экспортировать', 'err');
    const blob = new Blob([response.svg], { type: 'image/svg+xml' });
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement('a');
    anchor.href = url;
    anchor.download = `${bridge.prop('displayName', 'board') || 'board'}.svg`;
    anchor.click();
    URL.revokeObjectURL(url);
    status('SVG экспортирован', 'ok');
  }

  function toggleTheme() {
    const root = document.documentElement;
    const next = root.dataset.theme === 'dark' ? 'light' : 'dark';
    root.dataset.theme = next;
    status(next === 'dark' ? 'Тёмная тема' : 'Светлая тема', 'ok');
  }

  const layersPanel = createLayersPanel({
    list: dom.layersList,
    addButton: dom.layersAdd,
    removeButton: dom.layersRemove,
    panel: dom.layersPanel,
    closeButton: dom.layersClose,
    bridge,
    pageIndex: () => current,
    onChanged: () => layers.get(current)?.load(),
  });

  // ---------------------------------------------------------------- события

  bridge.on('documentReplaced', rebuild);
  bridge.on('documentChanged', (index) => {
    // Своя страница уже перерисована из ответа commitStroke/eraseStrokes.
    if (index !== current)
      layers.get(index)?.load();
  });
  bridge.on('dirtyChanged', refreshChrome);
  bridge.on('documentPathChanged', refreshChrome);
  bridge.on('statusChanged', refreshChrome);
  bridge.on('errorRaised', (code, message) => {
    status(`${message} (${code})`, 'err');
  });

  dom.undo.addEventListener('click', undo);
  dom.redo.addEventListener('click', redo);
  dom.save.addEventListener('click', save);
  dom.open.addEventListener('click', openDocument);
  dom.pageAdd.addEventListener('click', addPage);
  dom.pageDel.addEventListener('click', removePage);
  dom.pagePrev.addEventListener('click', () => activate(current - 1));
  dom.pageNext.addEventListener('click', () => activate(current + 1));
  dom.exportBtn.addEventListener('click', exportSvg);
  dom.themeBtn.addEventListener('click', toggleTheme);
  dom.layersBtn.addEventListener('click', () => layersPanel.toggle());
  dom.layersClose.addEventListener('click', () => layersPanel.close());

  const rerenderOptions = () => renderOptions(dom.options, state, rerenderOptions);
  const rail = bindRail(dom.rail, state, () => {
    rerenderOptions();
    dom.options.dataset.open = 'true';
    dom.viewport.style.cursor = state.key === 'eraser' ? 'cell'
      : (state.key === 'select' ? 'default' : 'crosshair');
  });
  rerenderOptions();
  dom.options.dataset.open = 'true';

  const help = bindHelp({
    overlay: dom.help,
    openButton: dom.helpOpen,
    closeButton: dom.helpClose,
  });

  function stepWidth(direction) {
    const list = state.key === 'eraser'
      ? ERASER_RADII
      : (state.key === 'highlighter' ? HIGHLIGHTER_WIDTHS : PEN_WIDTHS);
    const target = state.key === 'eraser' ? 'eraserMm' : state.key;
    const spec = state[target];
    const value = typeof spec === 'number' ? spec : spec.widthMm;
    const index = Math.max(0, list.indexOf(value));
    const next = list[Math.max(0, Math.min(list.length - 1, index + direction))];

    if (state.key === 'eraser')
      state.eraserMm = next;
    else
      spec.widthMm = next;
    rerenderOptions();
  }

  // Горизонтальный жест/скролл: одна страница за жест, без «перелистывания».
  dom.viewport.addEventListener('wheel', (event) => {
    const horizontal = Math.abs(event.deltaX) > Math.abs(event.deltaY);
    const delta = horizontal ? event.deltaX : (event.shiftKey ? event.deltaY : 0);
    if (delta === 0)
      return;

    event.preventDefault();
    const now = performance.now();
    if (now < wheelLockedUntil)
      return;
    wheelLockedUntil = now + WHEEL_LOCK_MS;
    activate(current + (delta > 0 ? 1 : -1));
  }, { passive: false });

  window.addEventListener('keydown', (event) => {
    if (event.key === 'F1') {
      event.preventDefault();
      help.toggle();
      return;
    }
    if (event.key === 'Escape') {
      if (help.isOpen) {
        help.close();
        return;
      }
      layers.get(current)?.clearSelection();
      return;
    }
    if (event.key === 'Delete' || event.key === 'Backspace') {
      layers.get(current)?.deleteSelection();
      return;
    }

    const ctrl = event.ctrlKey || event.metaKey;
    if (ctrl) {
      const key = event.key.toLowerCase();
      if (key === 'z') {
        event.preventDefault();
        if (event.shiftKey) redo(); else undo();
      } else if (key === 'y') {
        event.preventDefault();
        redo();
      } else if (key === 's') {
        event.preventDefault();
        save();
      } else if (key === 'o') {
        event.preventDefault();
        openDocument();
      }
      return;
    }

    switch (event.key) {
      case '1': rail.select('pen'); break;
      case '2': rail.select('highlighter'); break;
      case '3': rail.select('eraser'); break;
      case '4': rail.select('select'); break;
      case 'ArrowLeft': activate(current - 1); break;
      case 'ArrowRight': activate(current + 1); break;
      case '[': stepWidth(-1); break;
      case ']': stepWidth(1); break;
      default: break;
    }
  });

  rebuild();
  document.documentElement.removeAttribute('data-booting');
  status(`Готово — ${bridge.prop('version', '')}`, 'ok');
}

main().catch(fail);
