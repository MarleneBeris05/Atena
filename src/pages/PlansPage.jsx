import React from 'react';
import ActivityCalendar from '../components/ActivityCalendar';
import SpacedPlans from '../components/SpacedPlans';

export default function PlansPage({ subjects, topics, attempts, completed, spacedSessions, token, spaced }) {
  return <div className="plans-layout">
    <SpacedPlans subjects={subjects} topics={topics} token={token} data={spaced}/>
    <ActivityCalendar sessions={attempts} completed={completed} spacedSessions={spacedSessions}/>
  </div>;
}
