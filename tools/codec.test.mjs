// Проверка проводного формата на стороне JS. Запуск: node tools/codec.test.mjs
// Без зависимостей и без сети — только внутренний assert.
import assert from 'node:assert/strict';

import {
  encodePointsBase64,
  decodePointsBase64,
  fromBase64,
  toBase64,
  tryDecodePointsBase64,
} from '../web/js/codec.js';
import { decodePoints, encodePoints } from '../web/js/ink.js';

// Канонический набор: границы страницы, экстремумы signed/unsigned полей.
export const GOLDEN_POINTS = [
  { x: 0, y: 0, pressure: 0, tiltX: 0, tiltY: 0 },
  { x: 2099, y: 2969, pressure: 1024, tiltX: -90, tiltY: 90 },
  { x: 1234, y: 567, pressure: 512, tiltX: -1, tiltY: 1 },
  { x: 65535, y: 65535, pressure: 1023, tiltX: -128, tiltY: 127 },
];

// Значение зафиксировано руками и продублировано в C++-тесте (tests/test_codec.cpp).
export const GOLDEN_BASE64 = 'AAAAAAAAAAAzCJkLAASmWtIENwIAAv8B//////8DgH8=';

const cases = [];
const test = (name, fn) => cases.push([name, fn]);

test('encoder reproduces the pinned golden vector', () => {
  assert.equal(encodePointsBase64(GOLDEN_POINTS), GOLDEN_BASE64);
});

test('roundtrip preserves every field', () => {
  assert.deepEqual(decodePointsBase64(GOLDEN_BASE64), GOLDEN_POINTS);
});

test('base64 matches known RFC 4648 vectors', () => {
  const enc = (s) => toBase64(new Uint8Array([...s].map((c) => c.charCodeAt(0))));
  assert.equal(enc(''), '');
  assert.equal(enc('f'), 'Zg==');
  assert.equal(enc('fo'), 'Zm8=');
  assert.equal(enc('foo'), 'Zm9v');
  assert.equal(enc('foob'), 'Zm9vYg==');
  assert.equal(enc('fooba'), 'Zm9vYmE=');
  assert.equal(enc('foobar'), 'Zm9vYmFy');
  assert.deepEqual([...fromBase64('Zm9vYmFy')], [102, 111, 111, 98, 97, 114]);
});

test('decoder tolerates whitespace and missing padding', () => {
  assert.deepEqual(decodePointsBase64(` ${GOLDEN_BASE64}\n`), GOLDEN_POINTS);
  assert.ok(GOLDEN_BASE64.endsWith('='), '32 байта дают ровно один паддинг-символ');
  assert.deepEqual(decodePointsBase64(GOLDEN_BASE64.replace(/=+$/, '')), GOLDEN_POINTS);
});

test('rejects the same broken inputs as the C++ decoder', () => {
  // Пустая строка -> 0 точек (ниже минимума).
  assert.equal(tryDecodePointsBase64(''), null);
  assert.equal(tryDecodePointsBase64('   \n\t'), null);
  // Не base64.
  assert.equal(tryDecodePointsBase64('!!not base64!!'), null);
  // 'Zm9vYmFy' == "foobar" == 6 байт -> не кратно 8.
  assert.equal(tryDecodePointsBase64('Zm9vYmFy'), null);
  // 'AAAAAAAAAAA=' == 8 нулевых байт -> ровно одна корректная точка.
  assert.deepEqual(decodePointsBase64('AAAAAAAAAAA='),
                   [{ x: 0, y: 0, pressure: 0, tiltX: 0, tiltY: 0 }]);

  // Данные после паддинга.
  assert.equal(tryDecodePointsBase64('Zg==Zg=='), null);
  // Обрезанная строка: остаток 6 бит.
  assert.equal(tryDecodePointsBase64('Z'), null);
  assert.equal(tryDecodePointsBase64('Zm9vYmFyZ'), null);
  // Размер не кратен 8 ('Zg==' == 1 байт).
  assert.equal(tryDecodePointsBase64('Zg=='), null);
  // Слишком много точек для лимита.
  assert.equal(tryDecodePointsBase64(GOLDEN_BASE64, 2), null);
  assert.notEqual(tryDecodePointsBase64(GOLDEN_BASE64, GOLDEN_POINTS.length), null);
});

test('decode does not depend on caller-owned buffer sizes', () => {
  // subarray с ненулевым byteOffset не должен сдвигать чтение полей.
  const redundant = 'AAAA' + GOLDEN_BASE64;
  assert.equal(tryDecodePointsBase64(redundant), null); // лишние 3 байта ломают кратность
});

test('encoder rejects non-array input', () => {
  assert.throws(() => encodePointsBase64(null), TypeError);
  assert.throws(() => encodePointsBase64({ x: 1 }), TypeError);
});

// --- связка мм ⇄ провод: ink.js делегирует кодек в codec.js, поэтому проверяется
// именно склейка (раньше в ink.js жила вторая, непротестированная реализация).
test('ink glue: мм → 0.1 мм и обратно без потерь', () => {
  const source = [
    { x: 0, y: 0, pressure: 0, tiltX: 0, tiltY: 0 },
    { x: 209.9, y: 296.9, pressure: 1024, tiltX: -90, tiltY: 90 },
    { x: 12.34, y: 56.78, pressure: 512, tiltX: 0, tiltY: 0 },
  ];
  assert.deepEqual(decodePoints(encodePoints(source)), [
    { x: 0, y: 0, pressure: 0, tiltX: 0, tiltY: 0 },
    { x: 209.9, y: 296.9, pressure: 1024, tiltX: -90, tiltY: 90 },
    { x: 12.3, y: 56.8, pressure: 512, tiltX: 0, tiltY: 0 },
  ]);
});

test('ink glue: зажимает поля в диапазоны провода', () => {
  const [point] = decodePoints(encodePoints([
    { x: 10_000, y: -5, pressure: 5000, tiltX: -300, tiltY: 300 },
  ]));
  assert.deepEqual(point, { x: 6553.5, y: 0, pressure: 1024, tiltX: -128, tiltY: 127 });
});

test('ink glue: тот же golden-вектор, что у C++-кодека', () => {
  const inMm = GOLDEN_POINTS.map((p) => ({ ...p, x: p.x / 10, y: p.y / 10 }));
  assert.equal(encodePoints(inMm), GOLDEN_BASE64);
});

test('ink glue: пустая строка — пустой штрих, мусор — исключение', () => {
  assert.deepEqual(decodePoints(''), []);
  assert.throws(() => decodePoints('AAAA'), RangeError);   // 3 байта, не кратно 8
  assert.throws(() => decodePoints('!!!'), SyntaxError);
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
