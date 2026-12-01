import React, { useRef, useState } from 'react';
import Dialog from './Dialog';
import Flashcard from './Flashcard';
import { activities } from '../data/library';

const maxNotes = 12000;
const maxText = 24000;

function approvedEntry({ id, type, name, question, answer, options, correct, explanation }) {
  const entry = { id, question: question.trim() };
  return type === 'choice'
    ? { ...entry, name: name.trim(), options: options.map(option => option.trim()), correct, explanation: explanation.trim() }
    : { ...entry, answer: answer.trim() };
}

function validEntry(entry) {
  if (!entry.question) return false;
  if (!entry.options) return Boolean(entry.answer);
  return Boolean(entry.name) && entry.options.every(Boolean)
    && new Set(entry.options.map(option => option.toLowerCase())).size === entry.options.length;
}

export default function GenerateContentDialog({ topic, onGenerate, onSave, onClose, onAccount }) {
  const [notes, setNotes] = useState('');
  const [type, setType] = useState('flashcard');
  const [count, setCount] = useState('5');
  const [drafts, setDrafts] = useState([]);
  const [busy, setBusy] = useState('');
  const [feedback, setFeedback] = useState(null);
  const pending = useRef(false);
  const selected = drafts.filter(draft => draft.selected).map(approvedEntry);
  const canSave = selected.length > 0 && selected.every(validEntry);

  const update = (id, patch) => setDrafts(previous => previous.map(draft => draft.id === id ? { ...draft, ...patch } : draft));
  const run = async (action, task) => {
    if (pending.current) return;
    pending.current = true;
    setBusy(action);
    setFeedback(null);
    try { await task(); }
    catch (error) { setFeedback({ action, error }); }
    finally {
      pending.current = false;
      setBusy('');
    }
  };
  const renderFeedback = action => feedback?.action === action && (feedback.error ? <>
    <p className="storage-error" role="alert">{feedback.error.message}</p>
    {feedback.error.status === 401 && <button className="button" type="button" onClick={onAccount}>Volver a iniciar sesión</button>}
  </> : <p role="status">{feedback.message}</p>);

  return <Dialog title="Generar con IA" onClose={onClose} busy={!!busy}>
    <p>{topic.name} · Se enviarán a Gemini los apuntes que pegues aquí.</p>
    <form onSubmit={event => {
      event.preventDefault();
      if (!notes.trim()) {
        setFeedback({ action: 'generate', error: new Error('Pega tus apuntes antes de generar borradores.') });
        return;
      }
      run('generate', async () => {
        const response = await onGenerate(topic.id, type, { notes, count: Number(count) });
        setDrafts(response.drafts.map(draft => ({ ...draft, type, id: crypto.randomUUID(), selected: false })));
        setFeedback({ action: 'generate', message: response.drafts.length
          ? 'Revisa los borradores y marca los que quieras guardar.'
          : 'Puedes añadir más detalles a los apuntes para generar borradores.' });
      });
    }}>
      <fieldset className="form-controls" disabled={!!busy}>
        <label>Apuntes<textarea rows={6} required maxLength={maxNotes} value={notes} onChange={event => setNotes(event.target.value)}
          aria-describedby="notes-limit"/></label>
        <p id="notes-limit">Máximo 12 000 caracteres.</p>
        <label>Tipo de contenido<select value={type} onChange={event => setType(event.target.value)}>
          {['flashcard', 'choice'].map(id => <option value={id} key={id}>{activities[id]}</option>)}
        </select></label>
        <label>Cantidad de borradores<input type="number" min={1} max={10} required value={count}
          onChange={event => setCount(event.target.value)}/></label>
        <button className="button solid">{busy === 'generate' ? 'Generando borradores…' : 'Generar borradores'}</button>
      </fieldset>
    </form>
    {busy === 'generate' && <p role="status">Gemini está generando los borradores.</p>}
    {renderFeedback('generate')}
    {drafts.length > 0 && <form className="draft-review" onSubmit={event => {
      event.preventDefault();
      if (!canSave) return;
      run('save', async () => {
        await onSave(topic.id, drafts[0].type, selected);
        const saved = new Set(selected.map(entry => entry.id));
        setDrafts(previous => previous.filter(draft => !saved.has(draft.id)));
        setFeedback({ action: 'save', message: selected.length === 1
          ? 'Se guardó 1 borrador en tu cuenta.' : 'Se guardaron ' + selected.length + ' borradores en tu cuenta.' });
      });
    }}>
      <fieldset className="form-controls" disabled={!!busy}>
        <h3>Borradores</h3>
        {drafts.map((draft, index) => <article className="draft-card" aria-label={'Borrador ' + (index + 1)} key={draft.id}>
          <label className="draft-check"><input type="checkbox" checked={draft.selected}
            onChange={event => update(draft.id, { selected: event.target.checked })}/>Seleccionar borrador {index + 1}</label>
          {draft.type === 'choice' && <label>Título<input maxLength={300} value={draft.name}
            onChange={event => update(draft.id, { name: event.target.value })}/></label>}
          <label>Pregunta<textarea rows={3} maxLength={maxText} value={draft.question}
            onChange={event => update(draft.id, { question: event.target.value })}/></label>
          {draft.type === 'choice' ? <>
            {draft.options.map((option, optionIndex) => <label key={optionIndex}>Opción {optionIndex + 1}
              <input maxLength={maxText} value={option} onChange={event => {
                const value = event.target.value;
                update(draft.id, { options: draft.options.map((text, i) => i === optionIndex ? value : text) });
              }}/>
            </label>)}
            <label>Opción correcta<select value={draft.correct}
              onChange={event => update(draft.id, { correct: Number(event.target.value) })}>
              {draft.options.map((_, optionIndex) => <option key={optionIndex} value={optionIndex}>Opción {optionIndex + 1}</option>)}
            </select></label>
            <label>Explicación<textarea rows={3} maxLength={maxText} value={draft.explanation}
              onChange={event => update(draft.id, { explanation: event.target.value })}/></label>
          </> : <label>Respuesta<textarea rows={3} maxLength={maxText} value={draft.answer}
            onChange={event => update(draft.id, { answer: event.target.value })}/></label>}
          <details>
            <summary>Fragmento de los apuntes</summary>
            <blockquote className="draft-source">{draft.source}</blockquote>
          </details>
          {draft.type === 'flashcard' && <details>
            <summary>Vista previa de la flashcard</summary>
            <Flashcard item={draft}/>
          </details>}
        </article>)}
        {selected.length > 0 && !canSave && <p>Completa los campos de los borradores seleccionados y usa opciones diferentes.</p>}
        <button className="button solid" disabled={!canSave}>{busy === 'save' ? 'Guardando borradores…' : 'Guardar seleccionados'}</button>
      </fieldset>
    </form>}
    {busy === 'save' && <p role="status">Guardando el contenido en tu cuenta.</p>}
    {renderFeedback('save')}
  </Dialog>;
}
