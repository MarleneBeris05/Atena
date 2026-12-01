import React, { useEffect, useState } from 'react';
import Window from '../components/Window';
import Flashcard from '../components/Flashcard';
import ScopeFields from '../components/ScopeFields';
import { api, hasAccountApi } from '../data/api';
import { activities, learningPath, unassigned } from '../data/library';

export default function SharedMaterialPage({ shareToken, token, library, onImport, onAccount }) {
  const [material, setMaterial] = useState(null);
  const [error, setError] = useState(null);
  const [downloaded, setDownloaded] = useState(false);

  useEffect(() => {
    if (!shareToken || !hasAccountApi || !token) return;
    const controller = new AbortController();
    api('/material-shares/preview', { token, method: 'POST', body: { token: shareToken }, signal: controller.signal })
      .then(data => {
        if (controller.signal.aborted) return;
        setMaterial(data);
        setError(null);
      })
      .catch(error => { if (!controller.signal.aborted) setError(error); });
    return () => controller.abort();
  }, [shareToken, token]);

  function download() {
    const { expiresAt, ...content } = material;
    const file = new Blob([JSON.stringify(content, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(file);
    const link = document.createElement('a');
    link.href = url;
    link.download = 'atena-material.json';
    document.body.append(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    setDownloaded(true);
  }

  return <div className="page-stack">
    <Window title="Material compartido">
      {!hasAccountApi || !shareToken ? <p>Abre un enlace válido de Atena para ver el material.</p>
        : !token || error?.status === 401 ? <>
          <p>Inicia sesión en Atena para ver, descargar o añadir este material.</p>
          <button type="button" className="button solid" onClick={onAccount}>Iniciar sesión</button>
        </>
        : error ? <p role="alert" className="storage-error">{error.message}</p>
        : !material ? <p role="status">Cargando material…</p>
        : <>
          <div className="section-heading">
            <div><h2>{material.topic}</h2><p>{material.subject} · {activities[material.kind]}</p></div>
            <button type="button" className="button" onClick={download}>Descargar material</button>
          </div>
          {material.reviews.map((review, index) => <article className="content-row" key={index}>
            <details className="content-preview">
              <summary><strong>{review.type === 'flashcard' ? review.question : review.name}</strong></summary>
              {review.type === 'flashcard' ? <Flashcard item={review}/> : <>
                <p className="written">{review.question}</p>
                <ul>{review.options.map((option, index) => <li key={index}>{option}</li>)}</ul>
                <p>Respuesta correcta: {review.options[review.correct]}</p>
                {review.explanation && <p>{review.explanation}</p>}
              </>}
            </details>
          </article>)}
        </>}
    </Window>
    {token && !error && material && <Window title="Añadir a mi biblioteca">
      {downloaded && <p role="status">La descarga está lista. Puedes conservar una copia en tu biblioteca.</p>}
      {library && <ImportMaterial material={material} shareToken={shareToken} library={library} onImport={onImport}/>}
    </Window>}
  </div>;
}

function ImportMaterial({ material, shareToken, library, onImport }) {
  const subjects = library.subjects.filter(subject => subject.id !== unassigned.id
    || library.topics.some(topic => topic.subjectId === subject.id));
  const [mode, setMode] = useState(library.topics.length ? 'existing' : 'new');
  const [subjectId, setSubjectId] = useState(subjects[0]?.id ?? '');
  const newSubject = !subjectId;
  const [ids] = useState(() => ({ topicId: crypto.randomUUID(), subjectId: crypto.randomUUID() }));
  const [result, setResult] = useState(null);
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);

  if (result) return <>
    <p role="status">{result.added ? `Contenido añadido: ${result.added}.` : 'Ese material ya está en el tema.'}</p>
    <a className="button solid" href={learningPath(result.subjectId, result.topicId)}>Abrir tema</a>
  </>;

  return <form onSubmit={async event => {
    event.preventDefault();
    const data = new FormData(event.currentTarget);
    const destination = mode === 'existing' ? { mode, topicId: data.get('topicId') } : {
      mode, topicId: ids.topicId, name: data.get('topicName'),
      subjectId: newSubject ? ids.subjectId : subjectId,
      ...(newSubject && { subjectName: data.get('subjectName') }),
    };
    setBusy(true);
    setError('');
    try { setResult(await onImport(shareToken, destination)); }
    catch (error) { setError(error.message); }
    finally { setBusy(false); }
  }}>
    <fieldset className="form-controls" disabled={busy}>
      <label>Destino<select value={mode} onChange={event => setMode(event.target.value)}>
        {library.topics.length > 0 && <option value="existing">Tema existente</option>}
        <option value="new">Tema nuevo</option>
      </select></label>
      {mode === 'existing' ? <ScopeFields subjects={subjects.filter(subject =>
        library.topics.some(topic => topic.subjectId === subject.id))} topics={library.topics} required/>
        : <>
          <label>Nombre del tema nuevo<input name="topicName" required maxLength={300} defaultValue={material.topic}/></label>
          {subjects.length > 0 && <label>Materia<select value={subjectId} onChange={event => setSubjectId(event.target.value)}>
            {subjects.map(subject => <option key={subject.id} value={subject.id}>{subject.name}</option>)}
            <option value="">Crear materia</option>
          </select></label>}
          {newSubject && <label>Nombre de la materia nueva<input name="subjectName" required maxLength={300}
            defaultValue={material.subject}/></label>}
        </>}
      <button className="button solid">{busy ? 'Añadiendo…' : 'Añadir material'}</button>
    </fieldset>
    {error && <p role="alert" className="storage-error">{error}</p>}
  </form>;
}
