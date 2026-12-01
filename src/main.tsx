import { createRoot } from 'react-dom/client';

// Import polyfills first
import './lib/polyfills.ts';

// Run one-time data migrations before anything else mounts
import { migrateDesigns } from './lib/clientPortal.ts';
migrateDesigns();

import { runPageMigrations } from './lib/pageMigrations.ts';
runPageMigrations();

import App from './App.tsx';
import './index.css';

// Import Inter Variable font for modern, clean typography
import '@fontsource-variable/inter';

// Studio fonts
import '@fontsource/bebas-neue';
import '@fontsource-variable/oswald';
import '@fontsource-variable/montserrat';
import '@fontsource-variable/raleway';
import '@fontsource/black-ops-one';
import '@fontsource/righteous';
import '@fontsource/permanent-marker';

// A page file that fails to preload (stale cache after a deploy): clear caches and reload once
import { recoverFromChunkError } from './lib/chunkRecovery.ts';
window.addEventListener('vite:preloadError', (event) => {
  event.preventDefault();
  void recoverFromChunkError();
});

createRoot(document.getElementById("root")!).render(<App />);
