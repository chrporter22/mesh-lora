/** @type {import('tailwindcss').Config} */
export default {
  content: ['./index.html', './src/**/*.{ts,tsx}'],
  darkMode: 'class',
  theme: {
    extend: {
      colors: {
        bg:       '#0a0a0a',
        fg:       '#e5e5e5',
        accent:   '#22d3ee',
        warn:     '#facc15',
        danger:   '#ef4444',
        ok:       '#22c55e',
      },
      fontFamily: {
        mono: ['JetBrains Mono', 'ui-monospace', 'SFMono-Regular', 'monospace'],
      },
    },
  },
  plugins: [],
};
