// Обёртка над QWebChannel.
//
// Протокол с C++: каждый Q_INVOKABLE void-метод принимает первым аргументом
// token и отвечает сигналом actionFinished(token, result). Здесь это
// превращается в promise. Так исчезает разница между «метод возвращает
// значение» и «метод отдаёт результат в колбэк», и параллельные вызовы (штрих,
// undo, автосохранение) не перемешивают ответы.

const CALL_TIMEOUT_MS = 15000;
const DIALOG_TIMEOUT_MS = 15 * 60 * 1000;   // QFileDialog блокирует GUI-поток

export async function connectBridge() {
  const transport = window.qt?.webChannelTransport;
  if (!transport)
    throw new Error('qt.webChannelTransport отсутствует: setWebChannel не был вызван');

  const channel = await new Promise((resolve, reject) => {
    try {
      new QWebChannel(transport, resolve); // eslint-disable-line no-new
    } catch (error) {
      reject(error);
    }
  });

  const euler = channel.objects?.euler;
  if (!euler)
    throw new Error('объект "euler" не зарегистрирован на стороне C++');

  const pending = new Map();
  let nextToken = 1;

  euler.actionFinished.connect((token, result) => {
    const entry = pending.get(token);
    if (!entry)
      return;   // ответ на вызов, который уже отвалился по таймауту
    pending.delete(token);
    clearTimeout(entry.timer);
    entry.resolve(result || { ok: false, error: 'пустой ответ моста' });
  });

  function invoke(method, args, timeoutMs) {
    return new Promise((resolve, reject) => {
      const fn = euler[method];
      if (typeof fn !== 'function') {
        reject(new Error(`нет такого метода: ${method}`));
        return;
      }

      const token = nextToken++;
      const timer = setTimeout(() => {
        pending.delete(token);
        reject(new Error(`таймаут вызова ${method}`));
      }, timeoutMs);

      pending.set(token, { resolve, timer });

      try {
        fn.call(euler, token, ...args);
      } catch (error) {
        pending.delete(token);
        clearTimeout(timer);
        reject(error);
      }
    });
  }

  const call = (method, ...args) => invoke(method, args, CALL_TIMEOUT_MS);
  // Для методов с модальным диалогом: ждём, пока пользователь решит сам.
  const callModal = (method, ...args) => invoke(method, args, DIALOG_TIMEOUT_MS);

  const on = (signal, handler) => {
    const subscription = euler[signal];
    if (!subscription?.connect)
      throw new Error(`нет такого сигнала: ${signal}`);
    subscription.connect(handler);
  };

  // Свойства Q_PROPERTY: читаются синхронно, обновляются по NOTIFY.
  const prop = (name, fallback) => (euler[name] === undefined ? fallback : euler[name]);

  return { call, callModal, on, prop, raw: euler };
}
