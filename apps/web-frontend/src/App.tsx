import { useEffect, useState } from 'react';

type Tab = 'live' | 'drift' | 'eda' | 'backtest' | 'ai' | 'incidents' | 'settings';

const tabs: { id: Tab; label: string }[] = [
  { id: 'live',       label: 'Live' },
  { id: 'drift',      label: 'Drift' },
  { id: 'eda',        label: 'EDA' },
  { id: 'backtest',   label: 'Backtest' },
  { id: 'ai',         label: 'AI Assistant' },  // P3
  { id: 'incidents',  label: 'Incidents' },      // P3
  { id: 'settings',   label: 'Settings' },
];

export default function App() {
  const [active, setActive] = useState<Tab>('live');

  useEffect(() => {
    document.title = `mesh-lora — ${active}`;
  }, [active]);

  return (
    <div className="h-full flex flex-col">
      <header className="border-b border-fg/10 px-4 py-2 flex items-center gap-6">
        <h1 className="text-accent text-lg">mesh-lora</h1>
        <nav className="flex gap-1">
          {tabs.map((t) => (
            <button
              key={t.id}
              onClick={() => setActive(t.id)}
              className={`px-3 py-1 rounded text-sm ${
                active === t.id
                  ? 'bg-accent/15 text-accent'
                  : 'text-fg/70 hover:text-fg'
              }`}
            >
              {t.label}
            </button>
          ))}
        </nav>
      </header>
      <main className="flex-1 overflow-auto p-4">
        <div className="text-fg/60 text-sm">
          Tab &laquo;{active}&raquo; — implementation lands in P1/P2/P3 per PRD §8.
        </div>
      </main>
    </div>
  );
}
