// Панель слоёв: список слоёв текущей страницы. Управление идёт через мост в C++.
export function createLayersPanel({ list, addButton, removeButton, panel, closeButton, bridge, pageIndex, onChanged }) {
  async function refresh() {
    const response = await bridge.call('requestLayers', pageIndex());
    if (!response?.ok)
      return;
    const layers = response.layers || [];
    const active = response.active ?? 0;

    const fragment = document.createDocumentFragment();
    for (let i = 0; i < layers.length; i++) {
      const layer = layers[i];

      const row = document.createElement('div');
      row.className = 'layer-row';
      if (i === active)
        row.dataset.active = 'true';

      const eye = document.createElement('button');
      eye.type = 'button';
      eye.className = 'layer-toggle';
      eye.textContent = layer.visible ? '◉' : '○';
      eye.title = layer.visible ? 'Скрыть слой' : 'Показать слой';
      eye.addEventListener('click', async () => {
        await bridge.call('setLayerVisible', pageIndex(), i, !layer.visible);
        refresh();
        onChanged();
      });

      const lock = document.createElement('button');
      lock.type = 'button';
      lock.className = 'layer-toggle';
      lock.textContent = layer.locked ? '🔒' : '🔓';
      lock.title = layer.locked ? 'Разблокировать' : 'Заблокировать';
      lock.addEventListener('click', async () => {
        await bridge.call('setLayerLocked', pageIndex(), i, !layer.locked);
        refresh();
      });

      const name = document.createElement('button');
      name.type = 'button';
      name.className = 'layer-name';
      name.textContent = layer.name || `Слой ${i + 1}`;
      name.title = 'Сделать активным';
      name.addEventListener('click', async () => {
        await bridge.call('setActiveLayer', pageIndex(), i);
        refresh();
      });

      row.append(eye, lock, name);
      fragment.append(row);
    }
    list.replaceChildren(fragment);
  }

  addButton.addEventListener('click', async () => {
    const response = await bridge.call('addLayer', pageIndex(), 'Слой');
    if (response?.ok) {
      refresh();
      onChanged();
    }
  });

  removeButton.addEventListener('click', async () => {
    const info = await bridge.call('requestLayers', pageIndex());
    await bridge.call('removeLayer', pageIndex(), info?.active ?? 0);
    refresh();
    onChanged();
  });

  return {
    open() {
      panel.hidden = false;
      refresh();
    },
    close() {
      panel.hidden = true;
    },
    toggle() {
      if (panel.hidden) this.open();
      else this.close();
    },
    refresh,
  };
}
