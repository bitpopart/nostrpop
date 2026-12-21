import { useEffect } from 'react';
import { Download, X } from 'lucide-react';
import { saveRemoteFile } from '@/lib/magazineEmbed';

// Newest POP MAG issue, shown first on /magazine. The issue is a self-contained
// flipbook (public/pop-mag/*.html) plus its PDF.
const BASE = import.meta.env.BASE_URL || '/';
export const LATEST_ISSUE = {
  number: '007',
  title: '2026 POP Recap',
  tagline: 'Paint, neon, mystery boxes and a lot of airports.',
  html: `${BASE}pop-mag/POP-MAG-007-2026-POP-Recap.html`,
  pdf: `${BASE}pop-mag/POP-MAG-007-2026-POP-Recap.pdf`,
};

export const LATEST_ISSUE_BAR_HEIGHT = 64;

export function MagazineLatestIssue({ open, setOpen, showBar }: { open: boolean; setOpen: (v: boolean) => void; showBar: boolean }) {

  useEffect(() => {
    if (!open) return;
    const onKey = (e: KeyboardEvent) => { if (e.key === 'Escape') setOpen(false); };
    window.addEventListener('keydown', onKey);
    const prev = document.body.style.overflow;
    document.body.style.overflow = 'hidden';
    return () => { window.removeEventListener('keydown', onKey); document.body.style.overflow = prev; };
  }, [open, setOpen]);

  const pill = 'inline-flex items-center gap-1.5 rounded-full border-2 border-black px-4 py-1.5 text-sm font-bold font-mono transition-transform active:translate-y-0.5';

  return (
    <>
      {showBar && (
      <div
        className="flex items-center justify-between gap-3 px-3 sm:px-5 bg-[#12051f] border-b-4 border-yellow-300 text-white"
        style={{ height: LATEST_ISSUE_BAR_HEIGHT }}
      >
        <div className="min-w-0 flex items-center gap-3">
          <span className="shrink-0 rounded bg-pink-500 px-2 py-0.5 text-[11px] font-black tracking-widest -rotate-2">NEW</span>
          <div className="min-w-0 leading-tight">
            <div className="truncate font-mono text-sm sm:text-base font-bold">
              POP MAG #{LATEST_ISSUE.number} · {LATEST_ISSUE.title}
            </div>
            <div className="hidden sm:block truncate text-xs text-purple-200">{LATEST_ISSUE.tagline}</div>
          </div>
        </div>
        <div className="shrink-0 flex items-center gap-2">
          <button type="button" onClick={() => setOpen(true)} className={`${pill} bg-yellow-300 text-black`}>
            READ
          </button>
          <button type="button" onClick={() => void saveRemoteFile(LATEST_ISSUE.pdf, 'POP-MAG-007-2026-POP-Recap.pdf')} className={`${pill} bg-cyan-300 text-black`}>
            <Download className="h-4 w-4" /> PDF
          </button>
        </div>
      </div>
      )}

      {open && (
        <div className="fixed inset-0 z-[100] flex flex-col bg-[#12051f]" role="dialog" aria-label={`POP MAG #${LATEST_ISSUE.number}`}>
          <div className="flex items-center justify-between gap-3 px-3 sm:px-5 bg-[#0a0a0a] border-b-4 border-yellow-300" style={{ height: LATEST_ISSUE_BAR_HEIGHT }}>
            <div className="truncate font-mono text-sm font-bold text-white">POP MAG #{LATEST_ISSUE.number} · {LATEST_ISSUE.title}</div>
            <div className="flex items-center gap-2">
              <button type="button" onClick={() => void saveRemoteFile(LATEST_ISSUE.pdf, 'POP-MAG-007-2026-POP-Recap.pdf')} className={`${pill} bg-cyan-300 text-black`}>
                <Download className="h-4 w-4" /> PDF
              </button>
              <button type="button" onClick={() => setOpen(false)} aria-label="Close" className={`${pill} bg-yellow-300 text-black px-3`}>
                <X className="h-5 w-5" />
              </button>
            </div>
          </div>
          <iframe
            src={LATEST_ISSUE.html}
            title={`POP MAG #${LATEST_ISSUE.number}`}
            className="flex-1 w-full border-0"
            sandbox="allow-scripts allow-same-origin allow-popups allow-popups-to-escape-sandbox"
          />
        </div>
      )}
    </>
  );
}
