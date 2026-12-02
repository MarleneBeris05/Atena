import React, { useEffect, useRef, useState } from 'react';
import Window from './Window';
import { connectAtenaSerial, serialClock } from '../data/atenaSerial';

const errors = {
  firmware: 'La placa no respondió como Atena. Selecciona su puerto o actualiza el firmware.',
  disconnected: 'Se desconectó Atena. Vuelve a conectar el cable USB.',
  timeout: 'Atena tardó en responder. Vuelve a intentar y revisa su pantalla.',
  invalid: 'Revisa los datos e inténtalo de nuevo.',
  INVALID: 'Atena rechazó los datos. Revisa los campos e inténtalo de nuevo.',
  NO_WIFI: 'Atena no pudo conectarse. Revisa el nombre y la contraseña de tu red de 2.4 GHz.',
  NO_RTC: 'Atena no pudo ajustar su reloj. Revisa el módulo RTC de la placa.',
  STORAGE: 'Atena no pudo guardar los cambios en su memoria.',
  BUSY: 'Termina la actividad o la vinculación en la placa antes de configurar el Wi-Fi.',
};

export default function DeviceSetup() {
  const serial = window.isSecureContext && navigator.serial;
  const active = useRef(null);
  const [connected, setConnected] = useState(false);
  const [busy, setBusy] = useState('');
  const [ssid, setSsid] = useState('');
  const [password, setPassword] = useState('');
  const [mode, setMode] = useState('automatic');
  const [clock, setClock] = useState('');
  const [feedback, setFeedback] = useState({});

  useEffect(() => () => active.current?.controller.abort(), []);

  async function connect() {
    if (active.current) return;
    const session = { controller: new AbortController() };
    active.current = session;
    setFeedback({});
    setBusy('Conectando por USB…');
    try {
      session.link = await connectAtenaSerial(serial, session.controller.signal, () => {
        if (active.current !== session) return;
        disconnect();
        setFeedback({ error: errors.disconnected });
      });
      if (active.current === session) setConnected(true);
    } catch (error) {
      if (active.current !== session) return;
      active.current = null;
      if (error.name !== 'NotFoundError') {
        setFeedback({ error: errors[error.message] ?? 'No se abrió el puerto. Cierra el Monitor Serie u otra aplicación que esté usando Atena.' });
      }
    } finally {
      if (!session.controller.signal.aborted) setBusy('');
    }
  }

  async function disconnect() {
    const session = active.current;
    if (!session) return;
    setConnected(false);
    setPassword('');
    setBusy('Cerrando el puerto USB…');
    session.controller.abort();
    await session.link?.close();
    if (active.current === session) {
      active.current = null;
      setBusy('');
    }
  }

  async function save(command, data, waiting, success) {
    const session = active.current;
    if (!session?.link || session.saving) return;
    session.saving = true;
    setBusy(waiting);
    setFeedback({});
    try {
      const result = await session.link.request(command, data);
      if (result !== 'OK') throw new Error(result);
      if (command === 'WIFI') setPassword('');
      if (active.current === session) setFeedback({ message: success });
    } catch (error) {
      if (active.current === session && !session.controller.signal.aborted) {
        setFeedback({ error: errors[error.message] ?? 'Atena no pudo guardar la configuración.' });
      }
    } finally {
      session.saving = false;
      if (active.current === session && !session.controller.signal.aborted) setBusy('');
    }
  }

  return <Window title="Configuración por USB">
    <h2 className="section-title">Wi-Fi, fecha y hora</h2>
    {serial ? <>
      {!connected && <p>Conecta Atena con un cable USB de datos y selecciona su puerto.</p>}
      {connected ? <button type="button" className="button" onClick={disconnect}>Desconectar USB</button>
        : <button type="button" className="button solid" onClick={connect} disabled={!!busy}>Conectar por USB</button>}
      {connected && <>
        <form className="device-form" onSubmit={event => {
          event.preventDefault();
          const encoder = new TextEncoder();
          const networkLength = encoder.encode(ssid).length;
          const passwordLength = encoder.encode(password).length;
          if (!networkLength || networkLength > 32 || (passwordLength && (passwordLength < 8 || passwordLength > 63))) {
            setFeedback({ error: 'El nombre de la red debe tener hasta 32 bytes y la contraseña entre 8 y 63. Déjala vacía si la red es abierta.' });
            return;
          }
          save('WIFI', { ssid, password }, 'Probando la conexión de Atena…',
            'Atena se conectó a la red y la guardó. Elige Sincronizar en la placa para usarla.');
        }}>
          <h3>Red Wi-Fi de 2.4 GHz</h3>
          <label>Nombre de la red
            <input value={ssid} onChange={event => setSsid(event.target.value)} required maxLength={32}
              autoComplete="off" spellCheck={false} disabled={!!busy}/>
          </label>
          <label>Contraseña Wi-Fi
            <input type="password" value={password} onChange={event => setPassword(event.target.value)} maxLength={63}
              autoComplete="off" aria-describedby="atena-open-network" disabled={!!busy}/>
          </label>
          <p id="atena-open-network">Para una red abierta, deja vacía la contraseña.</p>
          <button className="button solid" disabled={!!busy}>Probar y guardar Wi-Fi</button>
        </form>
        <form className="device-form" onSubmit={event => {
          event.preventDefault();
          try {
            const date = mode === 'automatic' ? new Date() : new Date(clock);
            const data = serialClock(date);
            if (mode === 'manual') {
              const local = new Date(date.getTime() + data.offset * 60000).toISOString().slice(0, 16);
              if (local !== clock) throw new Error('Esa hora no existe en la zona horaria de esta computadora.');
            }
            save('CLOCK', data, 'Ajustando el reloj de Atena…', 'Fecha, hora y desfase horario guardados en Atena.');
          } catch (error) {
            setFeedback({ error: error.message });
          }
        }}>
          <h3>Reloj de Atena</h3>
          <label>Fecha y hora
            <select value={mode} onChange={event => setMode(event.target.value)} disabled={!!busy}>
              <option value="automatic">Usar la hora de esta computadora</option>
              <option value="manual">Elegir fecha y hora</option>
            </select>
          </label>
          {mode === 'manual' && <label>Ajuste manual
            <input type="datetime-local" value={clock} onChange={event => setClock(event.target.value)}
              min="2024-01-01T00:00" max="2099-12-31T23:59" required disabled={!!busy}/>
          </label>}
          <p>Zona horaria de esta computadora: {Intl.DateTimeFormat().resolvedOptions().timeZone}.</p>
          <button className="button solid" disabled={!!busy}>Ajustar fecha y hora</button>
        </form>
      </>}
      {busy && <p role="status">{busy}</p>}
      {feedback.message && <p role="status">{feedback.message}</p>}
      {feedback.error && <p className="storage-error" role="alert">{feedback.error}</p>}
    </> : <p>Abre Atena en Chrome o Edge de escritorio, desde HTTPS o localhost, para usar la configuración por USB.</p>}
  </Window>;
}
