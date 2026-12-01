import React, { useLayoutEffect, useRef, useState } from 'react';
import Window from '../components/Window';
import Flashcard from '../components/Flashcard';
import ScopeFields from '../components/ScopeFields';
import { activities, activityType, itemName, practicePath, subjectId } from '../data/library';

export default function PracticePage({ subjects, topics, items, query, onAttempt }) {
  const subjectFilter = query.get('materia') || '';
  const topicFilter = query.get('tema') || '';
  const activityFilter = query.get('actividad') || 'all';
  const itemFilter = query.get('contenido') || '';
  if (query.has('inicio') || itemFilter) {
    const topicsInScope = topics.filter(topic => (!subjectFilter || subjectId(topic) === subjectFilter)
      && (!topicFilter || topic.id === topicFilter));
    const scopedItems = items.filter(item => topicsInScope.some(topic => topic.id === item.topicId)
      && (activityFilter === 'all' || activityType(item) === activityFilter) && (!itemFilter || item.id === itemFilter));
    return <PracticeRun items={scopedItems} topics={topics} onAttempt={onAttempt}/>;
  }

  return <Window title="Bandeja de práctica">
    <h2 className="section-title">Elige qué practicar</h2>
    <form onSubmit={event => {
      event.preventDefault();
      const data = new FormData(event.currentTarget);
      location.hash = practicePath({
        subject: data.get('subjectId'), topic: data.get('topicId'), activity: data.get('activity'), start: true,
      });
    }}>
      <ScopeFields subjects={subjects} topics={topics} initialSubject={subjectFilter} initialTopic={topicFilter}/>
      <label>Actividad<select name="activity" defaultValue={activityFilter}>
        {Object.entries(activities).map(([value, name]) => <option value={value} key={value}>{name}</option>)}
      </select></label>
      {items.length ? <button className="button solid">Empezar práctica</button>
        : <><p>Añade contenido a un tema para empezar.</p><a className="button solid" href="#/aprendizaje">Ir a Aprendizaje</a></>}
    </form>
  </Window>;
}

function PracticeRun({ items, topics, onAttempt }) {
  const [index, setIndex] = useState(0);
  const [finished, setFinished] = useState(false);
  const item = items[index];
  const topic = item && topics.find(entry => entry.id === item.topicId);

  if (!items.length) return <Window title="Práctica">
    <h2 className="section-title">No hay contenido para esta actividad</h2>
    <div className="actions">
      <a className="button solid" href="#/repasos">Elegir otra actividad</a>
      <a className="button" href="#/aprendizaje">Ir a Aprendizaje</a>
    </div>
  </Window>;
  if (finished) return <Window title="Práctica">
    <h2 className="section-title">Práctica registrada</h2>
    <p>Intentos guardados: {items.length}</p>
    <a className="button solid" href="#/inicio">Volver a Inicio</a>
  </Window>;

  const last = index === items.length - 1;
  const advance = () => {
    if (!last) setIndex(index + 1);
    else setFinished(true);
  };

  return <Window title="Práctica" className="practice-window">
    <p className="practice-meta">{topic?.name} · {activities[activityType(item)]} · {index + 1} de {items.length}</p>
    <PracticeItem key={item.id} item={item} focusHeading={index > 0} onResult={result => onAttempt(item, topic, result)}
      onAdvance={advance} advanceLabel={last ? 'Finalizar práctica' : 'Siguiente actividad'}/>
  </Window>;
}

function PracticeItem({ item, focusHeading, onResult, onAdvance, advanceLabel }) {
  const [revealed, setRevealed] = useState(false);
  const [result, setResult] = useState(null);
  const [response, setResponse] = useState('');
  const heading = useRef(null);
  const advance = useRef(null);
  useLayoutEffect(() => {
    if (focusHeading) heading.current.focus();
  }, [focusHeading]);
  useLayoutEffect(() => {
    if (result) advance.current.focus();
  }, [result]);
  const type = activityType(item);
  const record = (correct, selected) => {
    if (result) return;
    setResult({ correct, selected });
    onResult({ correct, selected, response: response.trim() || undefined });
  };

  return <>
    <h2 className="section-title" ref={heading} tabIndex={-1}>{type === 'flashcard' ? 'Flashcard' : itemName(item)}</h2>
    {type === 'flashcard' ? <Flashcard item={item} onReveal={() => setRevealed(true)}/>
      : <p className="written question">{item.question}</p>}
    {type === 'choice' && <div className="choice-list">{item.options.map((option, index) =>
      <button key={index} className={'button answer' + (result && index === item.correct ? ' correct'
        : result?.selected === index ? ' incorrect' : '')} disabled={!!result} onClick={() => record(index === item.correct, index)}>
        {option}
      </button>)}</div>}
    {type === 'recall' && <label className="practice-response">Tu respuesta (opcional)
      <textarea rows={4} value={response} disabled={!!result} onChange={event => setResponse(event.target.value)}/>
    </label>}
    {!result && (type === 'recall' || revealed) && <div className="actions practice-actions">
      <button className="button solid" onClick={() => record(true)}>La recordé</button>
      <button className="button" onClick={() => record(false)}>Repasar</button>
    </div>}
    {result && <div className="answer-feedback">
      <div role="status"><strong>{result.correct ? (type === 'choice' ? '¡Correcto!' : 'Marcado como recordado')
        : (type === 'choice' ? 'Respuesta incorrecta' : 'Marcado para repasar')}</strong>
        {type === 'choice' && <p>{item.explanation || 'Respuesta correcta: ' + item.options[item.correct]}</p>}
      </div>
      <button className="button solid" ref={advance} onClick={onAdvance}>{advanceLabel}</button>
    </div>}
  </>;
}
