import { dateKey } from './study.js';

export const unassigned = { id: 'por-asignar', name: 'Por asignar' };
export const activities = {
  all: 'Todas las actividades',
  recall: 'Recuerdo activo',
  flashcard: 'Flashcards',
  choice: 'Opción múltiple',
};

export const subjectId = topic => topic.subjectId || unassigned.id;
export const activityType = item => item.type || 'choice';
export const itemName = item => item.name || item.question;

export function findLegacyReviewId(attempt, items) {
  const matches = items.filter(item => item.topicId === attempt.topicId && item.name === attempt.reviewName);
  return matches.length === 1 ? matches[0].id : null;
}

export function weeklyStats(attempts, completed, now) {
  const monday = new Date(now.getFullYear(), now.getMonth(), now.getDate() - (now.getDay() + 6) % 7);
  const start = dateKey(monday);
  const end = dateKey(now);
  const inWeek = entry => entry.date >= start && entry.date <= end;
  const week = attempts.filter(inWeek);
  const finished = completed.filter(inWeek);
  return {
    days: new Set([...week, ...finished].map(entry => entry.date)).size,
    cards: new Set(week.filter(entry => entry.type === 'flashcard' && entry.reviewId).map(entry => entry.reviewId)).size,
    attempts: week.length,
  };
}

export function mergeStudyAttempts(localAttempts, deviceEvents) {
  if (!deviceEvents.length) return localAttempts;
  const attempts = new Map(localAttempts.map(entry => [entry.id, entry]));
  for (const event of deviceEvents) {
    attempts.set(event.id, {
      id: event.id, date: dateKey(new Date(event.studiedAt)), timestamp: event.studiedAt,
      topicId: event.topicId, topicName: event.topicName, reviewId: event.cardId, reviewName: event.question,
      type: 'flashcard', correct: event.rating === 'remembered',
    });
  }
  const time = entry => new Date(entry.timestamp || entry.date + 'T00:00:00').getTime();
  return [...attempts.values()].sort((a, b) => time(a) - time(b));
}

export function topicsToRevisit(topics, attempts) {
  return topics.map(topic => {
    const entries = attempts.filter(entry => entry.topicId === topic.id);
    const latest = new Map();
    for (const entry of entries) {
      latest.set(entry.reviewId || entry.reviewName || entry.id, entry);
    }
    const pending = [...latest.values()].filter(entry => entry.correct === false);
    return {
      topic,
      cards: pending.filter(entry => entry.type === 'flashcard').length,
      errors: pending.filter(entry => !entry.type || entry.type === 'choice').length,
      recalls: pending.filter(entry => entry.type === 'recall').length,
      total: pending.length,
    };
  }).filter(entry => entry.total).sort((a, b) => b.total - a.total);
}

export const learningPath = (subject, topic) => '#/aprendizaje'
  + (subject ? '/' + encodeURIComponent(subject) : '')
  + (topic ? '/' + encodeURIComponent(topic) : '');

export function practicePath({ subject, topic, activity, item, start } = {}) {
  const query = new URLSearchParams();
  if (subject) query.set('materia', subject);
  if (topic) query.set('tema', topic);
  if (activity && activity !== 'all') query.set('actividad', activity);
  if (item) query.set('contenido', item);
  if (start) query.set('inicio', '1');
  const search = query.toString();
  return '#/repasos' + (search ? '?' + search : '');
}
