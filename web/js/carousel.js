// Карусель страниц A4: горизонтальная лента, активная страница по центру.
// Модуль владеет только DOM и навигацией; чернильный слой подключает app.js.

const INSTANT_RESTORE_MS = 32;

export function createCarousel({ viewport, track, onSlots }) {
  let pages = [];
  let slots = [];
  let index = 0;
  let count = 0;

  function build(pageCount) {
    count = Math.max(1, pageCount);
    index = Math.min(index, count - 1);

    track.replaceChildren();
    pages = [];
    slots = [];

    for (let i = 0; i < count; i++) {
      const page = document.createElement('div');
      page.className = 'page';
      page.dataset.label = String(i + 1);

      const slot = document.createElement('div');
      slot.className = 'slot';
      page.append(slot);

      track.append(page);
      pages.push(page);
      slots.push(slot);
    }

    updateActiveFlag();
    place(true);
    onSlots?.(slots, pages);
  }

  function updateActiveFlag() {
    pages.forEach((page, i) => {
      page.dataset.active = i === index ? 'true' : 'false';
    });
  }

  function pageWidth() {
    return pages[0]?.getBoundingClientRect().width ?? 0;
  }

  function gap() {
    const value = parseFloat(getComputedStyle(track).gap);
    return Number.isFinite(value) ? value : 0;
  }

  function place(instant) {
    const width = pageWidth();
    if (width <= 0)
      return;

    const offset = viewport.clientWidth / 2 - (index * (width + gap()) + width / 2);

    if (instant) {
      track.dataset.instant = 'true';
      track.style.transform = `translate3d(${offset}px, 0, 0)`;
      // Кадр без transition, иначе возврат из «мгновенного» режима анимируется.
      requestAnimationFrame(() => {
        setTimeout(() => delete track.dataset.instant, INSTANT_RESTORE_MS);
      });
    } else {
      delete track.dataset.instant;
      track.style.transform = `translate3d(${offset}px, 0, 0)`;
    }
  }

  function goTo(nextIndex, { instant = false } = {}) {
    const clamped = Math.max(0, Math.min(count - 1, nextIndex));
    if (clamped === index && !instant)
      return;
    index = clamped;
    updateActiveFlag();
    place(instant);
  }

  const observer = new ResizeObserver(() => place(true));
  observer.observe(viewport);

  return {
    build,
    goTo,
    next: () => goTo(index + 1),
    prev: () => goTo(index - 1),
    get index() { return index; },
    get count() { return count; },
    get pages() { return pages; },
    get slots() { return slots; },
    destroy() { observer.disconnect(); },
  };
}
