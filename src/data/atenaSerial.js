const encoder = new TextEncoder();
const timeoutError = () => new Error('timeout');

export function serialClock(date) {
  if (!Number.isFinite(date.getTime()) || date.getFullYear() < 2024 || date.getFullYear() > 2099) {
    throw new Error('Elige una fecha válida entre 2024 y 2099.');
  }
  return { utc: Math.floor(date.getTime() / 1000), offset: -date.getTimezoneOffset() };
}

export async function connectAtenaSerial(serial, signal, onDisconnect) {
  const port = await serial.requestPort();
  signal.throwIfAborted();
  await port.open({ baudRate: 115200 });

  let reader;
  let writer;
  let reading;
  let closing;
  let pending;
  let ready = false;
  let sequence = 0;
  let disconnected = false;

  async function read() {
    const decoder = new TextDecoder();
    let fragment = '';
    try {
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        const lines = (fragment + decoder.decode(value, { stream: true })).split('\n');
        fragment = lines.pop();
        if (fragment.length > 1024) fragment = '';
        for (const line of lines) {
          const match = /^ATENA (\d+) ([A-Z_]+)\r?$/.exec(line);
          if (match && pending && Number(match[1]) === pending.id) pending.resolve(match[2]);
        }
      }
    } catch {
      // A detached USB port also ends the read loop.
    } finally {
      disconnected = true;
      pending?.reject(new Error('disconnected'));
      if (ready && !closing) onDisconnect();
    }
  }

  function close() {
    if (!closing) {
      closing = Promise.resolve().then(async () => {
        signal.removeEventListener('abort', close);
        pending?.reject(new Error('disconnected'));
        await Promise.allSettled([reader?.cancel(), writer?.abort()]);
        await reading;
        reader?.releaseLock();
        writer?.releaseLock();
        await port.close().catch(() => {});
      });
    }
    return closing;
  }

  async function request(command, data, timeout = 16000) {
    if (closing || disconnected) throw new Error('disconnected');
    if (pending) throw new Error('busy');
    const id = ++sequence;
    const bytes = encoder.encode('\nATENA ' + id + ' ' + command + (data ? ' ' + JSON.stringify(data) : '') + '\n');
    if (bytes.length > 640) throw new Error('invalid');
    let timer;
    const response = new Promise((resolve, reject) => {
      pending = { id, resolve, reject };
      timer = setTimeout(() => reject(timeoutError()), timeout);
    });
    try {
      const [, result] = await Promise.all([writer.write(bytes), response]);
      return result;
    } finally {
      clearTimeout(timer);
      pending = undefined;
    }
  }

  try {
    signal.throwIfAborted();
    reader = port.readable.getReader();
    writer = port.writable.getWriter();
    signal.addEventListener('abort', close, { once: true });
    reading = read();
    // Some boards reset when their USB port is opened.
    for (let attempt = 0; attempt < 4; attempt++) {
      try {
        if (await request('INFO', undefined, 750) === 'READY') {
          if (disconnected) throw new Error('disconnected');
          ready = true;
          return { request, close };
        }
      } catch (error) {
        if (error.message !== 'timeout') throw error;
      }
    }
    throw new Error('firmware');
  } catch (error) {
    await close();
    throw error;
  }
}
