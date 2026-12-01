import React, { useEffect, useRef, useState } from 'react';
import Dialog from './Dialog';
import { api } from '../data/api';
import { activities } from '../data/library';

export default function ShareMaterialDialog({ topic, items, token, onClose, onAccount }) {
  const kinds = ['flashcard', 'choice'].filter(kind => items.some(item => item.type === kind));
  const [kind, setKind] = useState(kinds[0] || '');
  const [shares, setShares] = useState(null);
  const [created, setCreated] = useState(null);
  const [busy, setBusy] = useState(false);
  const [writing, setWriting] = useState(false);
  const [overwrite, setOverwrite] = useState(false);
  const [message, setMessage] = useState('');
  const [error, setError] = useState('');
  const writeRequest = useRef(null);
  const shareUrl = created && new URL('#/compartir/' + created.token, location.origin + location.pathname).href;
  const canWrite = window.isSecureContext && 'NDEFReader' in window;

  useEffect(() => {
    if (!token) return;
    const controller = new AbortController();
    api('/material-shares/topic/' + encodeURIComponent(topic.id), { token, signal: controller.signal })
      .then(data => { if (!controller.signal.aborted) setShares(data.shares); })
      .catch(error => {
        if (controller.signal.aborted) return;
        setError(error.message);
        setShares([]);
      });
    return () => controller.abort();
  }, [topic.id, token]);
  useEffect(() => () => writeRequest.current?.abort(), []);

  async function update(action) {
    setBusy(true);
    setError('');
    setMessage('');
    try { await action(); }
    catch (error) { setError(error.message); }
    finally { setBusy(false); }
  }

  async function writeTag() {
    const controller = new AbortController();
    writeRequest.current = controller;
    const timeout = setTimeout(() => controller.abort(), 30000);
    setError('');
    setMessage('');
    setWriting(true);
    try {
      await new window.NDEFReader().write({ records: [{ recordType: 'url', data: shareUrl }] }, {
        overwrite, signal: controller.signal,
      });
      setMessage('Enlace grabado. Acerca otro teléfono al tag para abrir el material.');
    } catch (error) {
      if (!controller.signal.aborted) setError(error.name === 'InvalidModificationError'
        ? 'La etiqueta ya contiene datos. Marca Reemplazar el contenido del tag si quieres reutilizarla.'
        : 'No se pudo escribir el tag. Revisa que el NFC esté activo y que la etiqueta sea regrabable.');
    } finally {
      clearTimeout(timeout);
      writeRequest.current = null;
      setWriting(false);
    }
  }

  return <Dialog title="Compartir material" onClose={onClose} busy={busy}>
    <p>{topic.name}</p>
    {!token ? <>
      <p>Inicia sesión para compartir el material de este tema.</p>
      {onAccount && <button type="button" className="button" onClick={onAccount}>Iniciar sesión</button>}
    </> : <>
      {kinds.length ? <form onSubmit={event => {
        event.preventDefault();
        update(async () => {
          const share = await api('/material-shares', { token, method: 'POST', body: { topicId: topic.id, kind } });
          setShares(previous => [share, ...previous]);
          setCreated(share);
        });
      }}>
        <fieldset className="form-controls" disabled={busy || writing || !shares}>
          <label>Material<select value={kind} onChange={event => setKind(event.target.value)}>
            {kinds.map(value => <option key={value} value={value}>{activities[value]}</option>)}
          </select></label>
          <p>El enlace dura 24 horas. Para ver el material se necesita una cuenta de Atena y el enlace.</p>
          <button className="button solid">{busy ? 'Guardando…' : 'Crear enlace'}</button>
        </fieldset>
      </form> : <p>Añade flashcards o preguntas de opción múltiple a este tema para compartirlas.</p>}
      {shareUrl && <section className="content-group">
        <label>Enlace para el tag NFC<input readOnly value={shareUrl} onFocus={event => event.target.select()}/></label>
        {location.protocol !== 'https:' && <p>Abre Atena desde su URL HTTPS para grabar un enlace accesible desde otro teléfono.</p>}
        <div className="actions">
          {navigator.clipboard && <button type="button" className="button" onClick={async () => {
            try {
              await navigator.clipboard.writeText(shareUrl);
              setError('');
              setMessage('Enlace copiado.');
            } catch {
              setError('Selecciona y copia el enlace desde el campo de texto.');
            }
          }}>Copiar enlace</button>}
          <a className="button" href={shareUrl} target="_blank" rel="noreferrer">Abrir enlace</a>
          {canWrite && <button type="button" className="button solid" disabled={busy || writing} onClick={writeTag}>Grabar tag NFC</button>}
        </div>
        {canWrite ? <label>
          <input type="checkbox" checked={overwrite} disabled={writing} onChange={event => setOverwrite(event.target.checked)}/>
          {' '}Reemplazar el contenido del tag
        </label> : <p>Para grabarlo desde otro dispositivo, copia el enlace en una app que escriba registros URL en tags NFC.</p>}
        {writing && <div className="actions">
          <p role="status">Acerca el tag NFC al teléfono.</p>
          <button type="button" className="button" onClick={() => writeRequest.current?.abort()}>Cancelar grabación</button>
        </div>}
      </section>}
      {shares?.length > 0 && <section className="content-group">
        <h3>Enlaces activos</h3>
        {shares.map(share => <article className="content-row" key={share.id}>
          <div><strong>{activities[share.kind]} · {share.count}</strong>
            <p>Vence {new Date(share.expiresAt).toLocaleString('es-MX')}</p></div>
          <button type="button" className="button" disabled={busy || writing} onClick={() => update(async () => {
            await api('/material-shares/' + share.id, { token, method: 'DELETE' });
            setShares(previous => previous.filter(entry => entry.id !== share.id));
            if (created?.id === share.id) setCreated(null);
            setMessage('Enlace desactivado.');
          })}>Desactivar</button>
        </article>)}
      </section>}
    </>}
    {error && <p role="alert" className="storage-error">{error}</p>}
    {message && <p role="status">{message}</p>}
  </Dialog>;
}
