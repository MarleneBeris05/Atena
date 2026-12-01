import { useEffect, useMemo, useState } from 'react';
import { api } from '../data/api';
import { dateKey } from '../data/study';

function dateInZone(now, timeZone) {
  try {
    const parts = new Intl.DateTimeFormat('en-CA', {
      timeZone, year: 'numeric', month: '2-digit', day: '2-digit',
    }).formatToParts(now);
    return ['year', 'month', 'day'].map(type => parts.find(part => part.type === type).value).join('-');
  } catch {
    return dateKey(now);
  }
}

export default function useSpacedPlans(token, page, now) {
  const [plans, setPlans] = useState(null);
  const [error, setError] = useState('');
  const [revision, setRevision] = useState(0);
  const active = Boolean(token) && ['inicio', 'planes'].includes(page);
  useEffect(() => {
    if (!active) return;
    const controller = new AbortController();
    let timer;
    async function load() {
      try {
        const data = await api('/spaced-plans', { token, signal: controller.signal });
        if (controller.signal.aborted) return;
        setPlans(data.plans);
        setError('');
      } catch (error) {
        if (!controller.signal.aborted) setError(error.message);
      } finally {
        if (!controller.signal.aborted) timer = setTimeout(load, 8000);
      }
    }
    load();
    return () => {
      controller.abort();
      clearTimeout(timer);
    };
  }, [active, token, revision]);
  const displayPlans = useMemo(() => plans?.map(plan => {
    const today = dateInZone(now, plan.timeZone);
    return {
      ...plan,
      sessions: plan.sessions.map(session => session.status === 'scheduled' && (session.date < today || today >= plan.examDate)
        ? { ...session, status: 'expired' } : session),
    };
  }), [plans, now]);
  return { plans: displayPlans, error, refresh: () => setRevision(previous => previous + 1) };
}
