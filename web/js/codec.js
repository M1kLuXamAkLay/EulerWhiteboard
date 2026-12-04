// Кодек точек для веб-клиента. Зеркало src/ink/codec.cpp — любое расхождение
// в этом файле ломает совместимость с C++ (см. tests/test_codec.cpp и
// пиннутый golden-вектор в tools/codec.test.mjs).
//
// Формат на проводе: little-endian, ровно 8 байт на точку
//   [0..1] x u16 | [2..3] y u16 | [4..5] pressure u16 | [6] tiltX i8 | [7] tiltY i8
// Координаты — в единицах 0.1 мм, ровно как у ink::Point.

export const kMinPointsPerStroke = 1;
export const kMaxPointsPerStroke = 20000;

const POINT_BYTES = 8;
const ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

const REVERSE = new Int16Array(256).fill(-1);
for (let i = 0; i < ALPHABET.length; i++)
  REVERSE[ALPHABET.charCodeAt(i)] = i;

export function toBase64(bytes) {
  let binary = '';
  // По кускам: String.fromCharCode.apply на мегабайтном массиве падает.
  const CHUNK = 0x8000;
  for (let i = 0; i < bytes.length; i += CHUNK)
    binary += String.fromCharCode.apply(null, bytes.subarray(i, i + CHUNK));
  return btoa(binary);
}

// Разбор терпим к пробелам и отсутствию паддинга, но не к данным после '='.
export function fromBase64(text) {
  if (typeof text !== 'string')
    throw new TypeError('ожидалась base64-строка');

  const out = new Uint8Array(Math.floor((text.length * 3) / 4) + 3);
  let length = 0;
  let buffer = 0;
  let bits = 0;
  let padded = false;

  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (ch === '\n' || ch === '\r' || ch === ' ' || ch === '\t')
      continue;
    if (ch === '=') {
      padded = true;
      continue;
    }
    if (padded)
      throw new SyntaxError('данные после паддинга');

    const value = REVERSE[text.charCodeAt(i)];
    if (value < 0)
      throw new SyntaxError('символ не из base64');

    buffer = ((buffer << 6) | value) & 0xFFFFFF;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[length++] = (buffer >> bits) & 0xFF;
    }
  }

  // Остаток ровно в один base64-символ — строка обрезана.
  if (bits >= 6)
    throw new SyntaxError('обрезанная base64-строка');

  return out.subarray(0, length);
}

export function encodePointsBase64(points) {
  if (!Array.isArray(points))
    throw new TypeError('ожидался массив точек');

  const bytes = new Uint8Array(points.length * POINT_BYTES);
  const view = new DataView(bytes.buffer);

  for (let i = 0; i < points.length; i++) {
    const point = points[i];
    const offset = i * POINT_BYTES;
    view.setUint16(offset, point.x & 0xFFFF, true);
    view.setUint16(offset + 2, point.y & 0xFFFF, true);
    view.setUint16(offset + 4, point.pressure & 0xFFFF, true);
    view.setInt8(offset + 6, point.tiltX | 0);
    view.setInt8(offset + 7, point.tiltY | 0);
  }

  return toBase64(bytes);
}

export function decodePointsBase64(text, maxPoints = kMaxPointsPerStroke) {
  const bytes = fromBase64(text);

  if (bytes.length % POINT_BYTES !== 0)
    throw new RangeError('длина не кратна размеру точки');

  const count = bytes.length / POINT_BYTES;
  if (count < kMinPointsPerStroke)
    throw new RangeError('штрих не содержит ни одной точки');
  if (count > maxPoints)
    throw new RangeError(`слишком много точек: ${count} > ${maxPoints}`);

  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const points = new Array(count);

  for (let i = 0; i < count; i++) {
    const offset = i * POINT_BYTES;
    points[i] = {
      x: view.getUint16(offset, true),
      y: view.getUint16(offset + 2, true),
      pressure: view.getUint16(offset + 4, true),
      tiltX: view.getInt8(offset + 6),
      tiltY: view.getInt8(offset + 7),
    };
  }

  return points;
}

export function tryDecodePointsBase64(text, maxPoints = kMaxPointsPerStroke) {
  try {
    return decodePointsBase64(text, maxPoints);
  } catch {
    return null;
  }
}
