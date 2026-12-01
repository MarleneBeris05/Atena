import React, { useEffect, useState } from 'react';
import Window from './Window';
import { api } from '../data/api';

const empty = { workMinutes: '', breakMinutes: '' };
const maxMinutes = 2147483647;
const fields = [
  ['workMinutes', 'Tiempo de trabajo (min)'],
  ['breakMinutes', 'Tiempo de descanso (min)'],
];

export default function Pomodoros({ token, onAccount }) {
  return <div className="pomodoros">
    {token ? <AccountPomodoros token={token}/> : <Window title="Pomodoros">
      <p>{onAccount ? 'Inicia sesión para guardar tus Pomodoros y sincronizarlos con Atena.'
        : 'Conecta la API de Atena para guardar y sincronizar tus Pomodoros.'}</p>
      {onAccount && <button className="button solid" onClick={onAccount}>Iniciar sesión</button>}
    </Window>}
  </div>;
}

function AccountPomodoros({ token }) {
  const [pomodoros, setPomodoros] = useState(null);
  const [revision, setRevision] = useState(0);
  const [form, setForm] = useState(null);
  const [loadError, setLoadError] = useState('');
  const [error, setError] = useState('');
  const [status, setStatus] = useState('');
  const [busy, setBusy] = useState(false);
  const editing = form?.id;

  useEffect(() => {
    const controller = new AbortController();
    api('/pomodoros', { token, signal: controller.signal })
      .then(data => setPomodoros(data.pomodoros))
      .catch(error => { if (!controller.signal.aborted) setLoadError(error.message); });
    return () => controller.abort();
  }, [token, revision]);

  function openForm(entry = empty) {
    setForm(entry);
    setError('');
    setStatus('');
  }

  async function save(task, message) {
    setBusy(true);
    setError('');
    setStatus('');
    try {
      await task();
      setStatus(message);
    } catch (error) {
      setError(error.message);
    } finally {
      setBusy(false);
    }
  }

  function submit(event) {
    event.preventDefault();
    const body = { workMinutes: Number(form.workMinutes), breakMinutes: Number(form.breakMinutes) };
    if (Object.values(body).some(value => !Number.isInteger(value) || value < 1 || value > maxMinutes)) {
      setError('Introduce minutos enteros positivos para ambos tiempos.');
      return;
    }
    save(async () => {
      const entry = await api(editing ? '/pomodoros/' + editing : '/pomodoros', {
        token, method: editing ? 'PUT' : 'POST', body,
      });
      setPomodoros(list => editing ? list.map(previous => previous.id === entry.id ? entry : previous)
        : [...list, entry]);
      setForm(null);
    }, 'Pomodoro guardado.');
  }

  function remove(entry, label) {
    if (!window.confirm('¿Eliminar el Pomodoro de ' + label + '?')) return;
    save(async () => {
      await api('/pomodoros/' + entry.id, { token, method: 'DELETE' });
      if (editing === entry.id) setForm(null);
      setPomodoros(list => list.filter(previous => previous.id !== entry.id));
    }, 'Pomodoro eliminado.');
  }

  return <Window title="Pomodoros">
    {pomodoros && <div className="section-heading">
      <button className="button solid" type="button" disabled={busy} aria-expanded={Boolean(form)}
        onClick={() => { if (!form || editing) openForm(); }}>Crear Pomodoro</button>
    </div>}
    {form && <form key={editing || 'new'} className="section-title" onSubmit={submit}
      aria-label={editing ? 'Editar Pomodoro' : 'Crear Pomodoro'}>
      {editing && <h2 className="section-title">Editar Pomodoro</h2>}
      <fieldset className="form-controls" disabled={busy}>
        <div className="form-columns">
          {fields.map(([field, label], index) => <label key={field}>{label}
            <input type="number" inputMode="numeric" required min="1" max={maxMinutes} step="1" value={form[field]}
              autoFocus={index === 0} onChange={event => setForm(previous => ({ ...previous, [field]: event.target.value }))}/>
          </label>)}
        </div>
        <div className="actions">
          <button className="button solid">{busy ? 'Guardando…' : 'Guardar Pomodoro'}</button>
          <button className="button" type="button" onClick={() => { setForm(null); setError(''); }}>
            {editing ? 'Cancelar edición' : 'Cancelar'}
          </button>
        </div>
      </fieldset>
    </form>}
    {error && <p role="alert" className="storage-error">{error}</p>}
    {status && <p role="status">{status}</p>}
    <p>Elige <strong>Sincronizar</strong> en el menú de tu Atena vinculada para actualizar la lista.
      Puedes vincular tu ESP32 en <a href="#/dispositivo">Dispositivo</a>.</p>
    {loadError && <>
      <p role="alert" className="storage-error">{loadError}</p>
      <button className="button" onClick={() => { setLoadError(''); setRevision(value => value + 1); }}>Reintentar</button>
    </>}
    {!pomodoros && !loadError && <p role="status">Cargando Pomodoros…</p>}
    {pomodoros?.length === 0 && <p>Aún no tienes Pomodoros.</p>}
    {pomodoros?.map(entry => {
      const label = `${entry.workMinutes} min de trabajo · ${entry.breakMinutes} min de descanso`;
      return <article className="content-row" key={entry.id}>
        <strong>{label}</strong>
        <div className="actions">
          <button className="button" aria-label={'Editar ' + label} disabled={busy}
            onClick={() => openForm(entry)}>Editar</button>
          <button className="button" aria-label={'Eliminar ' + label} disabled={busy}
            onClick={() => remove(entry, label)}>Eliminar</button>
        </div>
      </article>;
    })}
  </Window>;
}
