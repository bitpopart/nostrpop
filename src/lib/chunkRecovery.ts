/**
 * Recovery for "a page file could not be loaded" errors.
 *
 * Pages are lazy-loaded. After a new deploy (or with a stale cached copy of the
 * site) the browser can ask for a page file that no longer exists, or get an
 * HTML error page back instead of the script. React then unmounts the whole
 * app and the visitor sees a white page.
 *
 * Recovery: clear the service worker and its caches, then reload once. A
 * guard stops an endless reload loop when the problem is not a stale cache.
 */

const GUARD_KEY = 'chunk-recovery-at';
const GUARD_MS = 60_000;

export function isChunkError(err: unknown): boolean {
  const msg = String((err as { message?: string } | null)?.message ?? err ?? '');
  const name = String((err as { name?: string } | null)?.name ?? '');
  return (
    name === 'ChunkLoadError' ||
    /Failed to fetch dynamically imported module/i.test(msg) ||
    /error loading dynamically imported module/i.test(msg) ||
    /Importing a module script failed/i.test(msg) ||
    /Loading (CSS )?chunk [\w-]+ failed/i.test(msg) ||
    /Unable to preload CSS/i.test(msg)
  );
}

/** Clear caches and reload once. Returns false when it already tried recently. */
export async function recoverFromChunkError(): Promise<boolean> {
  try {
    const last = Number(sessionStorage.getItem(GUARD_KEY) || 0);
    if (last && Date.now() - last < GUARD_MS) return false;
    sessionStorage.setItem(GUARD_KEY, String(Date.now()));
  } catch { /* storage blocked: still try once */ }

  try {
    if ('serviceWorker' in navigator) {
      const regs = await navigator.serviceWorker.getRegistrations();
      await Promise.all(regs.map((r) => r.unregister()));
    }
    if ('caches' in window) {
      const keys = await caches.keys();
      await Promise.all(keys.map((k) => caches.delete(k)));
    }
  } catch { /* best effort */ }

  window.location.reload();
  return true;
}
