// Статическая проверка веб-слоя: import-граф, ассеты, CSP, offline-инварианты.
// Запуск: node tools/verify-web.mjs   (из корня репозитория или из Makefile)
// Без зависимостей и без сети: только fs/path.
//
// Зачем: рендеринг живёт в браузере QtWebEngine, где 404 модуля выглядит как
// молчаливо неработающая доска. Проверка ловит это до запуска приложения.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const WEB = path.join(ROOT, 'web');
const INDEX = path.join(WEB, 'index.html');

// Пути, которые обслуживает не файловая система, а SchemeHandler из ресурсов Qt.
const SERVED_BY_QT = new Set(['/qtwebchannel.js']);

const cases = [];
const test = (name, fn) => cases.push([name, fn]);

const read = (abs) => fs.readFileSync(abs, 'utf8');

const walk = (dir) => {
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const abs = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...walk(abs));
    else out.push(abs);
  }
  return out.sort();
};

const toWebPath = (abs) => `/${path.relative(WEB, abs).split(path.sep).join('/')}`;

// Разрешает ссылку из документа/модуля в абсолютный путь внутри web/.
const resolveRef = (ref, fromAbs) => {
  if (ref.startsWith('/')) return path.join(WEB, ref);
  return path.resolve(path.dirname(fromAbs), ref);
};

const html = read(INDEX);
const htmlIds = new Set([...html.matchAll(/\bid="([^"]+)"/g)].map((m) => m[1]));
const htmlRefs = [...html.matchAll(/\b(?:src|href)="([^"]+)"/g)].map((m) => m[1]);
const moduleEntry = [...html.matchAll(/<script\b[^>]*\btype="module"[^>]*\bsrc="([^"]+)"/g)]
  .map((m) => m[1]);

const IMPORT_RE = /(?:\bfrom\s*|\bimport\s*\(\s*|\bimport\s*)['"]([^'"]+)['"]/g;
const CSS_URL_RE = /url\(\s*['"]?([^'")]+)['"]?\s*\)/g;

// Граф обхода: индекс, стили и модули вместе с их ресурсами.
const reachable = new Set([toWebPath(INDEX)]);
const queue = [];

for (const ref of htmlRefs) {
  if (ref.startsWith('data:')) continue;
  queue.push([ref, INDEX]);
}

const visit = (ref, fromAbs) => {
  if (/^(?:[a-z]+:)?\/\//i.test(ref) || ref.startsWith('data:')) return;
  if (SERVED_BY_QT.has(ref)) return;
  const abs = resolveRef(ref, fromAbs);
  if (!abs.startsWith(WEB + path.sep)) throw new Error(`ссылка за пределы web/: ${ref}`);
  if (!fs.existsSync(abs)) throw new Error(`файл не найден: ${ref} (из ${toWebPath(fromAbs)})`);
  reachable.add(toWebPath(abs));

  if (abs.endsWith('.css')) {
    for (const m of read(abs).matchAll(CSS_URL_RE)) visit(m[1], abs);
  } else if (abs.endsWith('.js')) {
    for (const m of read(abs).matchAll(IMPORT_RE)) visit(m[1], abs);
  }
};

while (queue.length) {
  const [ref, from] = queue.shift();
  visit(ref, from);
}

test('index.html на месте и непустой', () => {
  if (!fs.existsSync(INDEX)) throw new Error('web/index.html отсутствует');
  if (html.length < 512) throw new Error('index.html подозрительно короткий');
});

test('все ссылки index.html и граф импортов разрешаются', () => {
  if (!moduleEntry.length) throw new Error('нет <script type="module" src=...>');
  // Обход уже выполнен выше: любая неразрешённая ссылка бросила исключение.
  if (reachable.size < 5) throw new Error(`достижимо всего ${reachable.size} файл(ов)`);
});

test('нет внешних ресурсов — приложение работает офлайн', () => {
  const offending = [];
  for (const abs of walk(WEB)) {
    if (!/\.(?:html|css|js|mjs)$/.test(abs)) continue;
    const text = read(abs);
    for (const m of text.matchAll(/(?:https?:)?\/\/[a-z0-9.-]+\.[a-z]{2,}/gi)) {
      offending.push(`${toWebPath(abs)}: ${m[0]}`);
    }
  }
  if (offending.length) throw new Error(`внешние URL:\n        ${offending.join('\n        ')}`);
});

test('CSP запрещает inline-скрипты и сторонние источники', () => {
  const meta = html.match(/http-equiv="Content-Security-Policy"\s+content="([^"]+)"/);
  if (!meta) throw new Error('нет meta Content-Security-Policy');
  for (const directive of ["default-src 'self'", "script-src 'self'", "font-src 'self'"]) {
    if (!meta[1].includes(directive)) throw new Error(`в CSP нет «${directive}»`);
  }
  if (/<script\b(?![^>]*\bsrc=)[^>]*>/.test(html)) {
    throw new Error('inline <script> без src — CSP его заблокирует');
  }
});

test('каждый id из getElementById существует в разметке', () => {
  const missing = [];
  for (const abs of walk(path.join(WEB, 'js'))) {
    for (const m of read(abs).matchAll(/getElementById\(\s*['"]([^'"]+)['"]\s*\)/g)) {
      if (!htmlIds.has(m[1])) missing.push(`${toWebPath(abs)}: #${m[1]}`);
    }
  }
  if (missing.length) throw new Error(`нет таких id:\n        ${missing.join('\n        ')}`);
});

test('шрифты — настоящие woff2', () => {
  const fonts = walk(path.join(WEB, 'fonts'));
  if (!fonts.length) throw new Error('нет ни одного шрифта');
  for (const abs of fonts) {
    if (!abs.endsWith('.woff2')) continue;
    const head = fs.readFileSync(abs).subarray(0, 4).toString('latin1');
    if (head !== 'wOF2') throw new Error(`${toWebPath(abs)}: сигнатура «${head}», а не wOF2`);
  }
});

test('в web/ нет файлов вне import-графа', () => {
  const orphans = walk(WEB)
    .map(toWebPath)
    .filter((p) => !reachable.has(p));
  if (orphans.length) {
    throw new Error(`не подключены ниоткуда:\n        ${orphans.join('\n        ')}`);
  }
});

test('все модули разбираются как ESM', () => {
  const check = (abs) => spawnSync(process.execPath,
    ['--check', '--experimental-default-type=module', abs], { encoding: 'utf8' });

  const probe = check(path.join(WEB, 'js', 'tools.js'));
  if (probe.status !== 0 && /bad option/i.test(probe.stderr || '')) {
    console.log('        (пропуск: этот node не знает --experimental-default-type)');
    return;
  }

  const failures = [];
  for (const abs of walk(path.join(WEB, 'js'))) {
    const res = check(abs);
    if (res.status !== 0)
      failures.push(`${toWebPath(abs)}: ${(res.stderr || '').trim().split('\n').pop()}`);
  }
  if (failures.length) throw new Error(failures.join('\n        '));
});

let failed = 0;
for (const [name, fn] of cases) {
  try {
    fn();
    console.log(`[ ok ]  ${name}`);
  } catch (error) {
    failed += 1;
    console.error(`[FAIL]  ${name}\n        ${error.message}`);
  }
}
console.log(`\n${cases.length} case(s), ${failed} failure(s)`);
process.exit(failed === 0 ? 0 : 1);
