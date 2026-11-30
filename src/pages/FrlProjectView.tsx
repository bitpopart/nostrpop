import { useState, useEffect } from 'react';
import { useParams, useNavigate } from 'react-router-dom';
import { useNostr } from '@nostrify/react';
import { useQuery } from '@tanstack/react-query';
import { useSeoMeta } from '@unhead/react';
import { Button } from '@/components/ui/button';
import { Skeleton } from '@/components/ui/skeleton';
import { ArrowLeft } from 'lucide-react';
import { nip19 } from 'nostr-tools';
import { getMemoryHtml, loadSiteHtml, readProjectMeta, writeProjectMeta } from '@/lib/siteHtml';

const ADMIN_NPUB = 'npub1gwa27rpgum8mr9d30msg8cv7kwj2lhav2nvmdwh3wqnsa5vnudxqlta2sz';
const ADMIN_PUBKEY = nip19.decode(ADMIN_NPUB).data as string;

const _FILE_RE = /\.(pdf|zip|docx?|xlsx?|pptx?|mp4|mp3|png|jpe?g|gif|svg|webp|exe|dmg|apk)(\?|$)/i;

/**
 * Intercepts ALL anchor clicks in the iframe:
 * - Download links  → postMessage __download__
 * - Internal links  → postMessage __navigate__ (React Router, no double header)
 * - External links  → open in new tab
 */
function injectLinkBridge(html: string): string {
  const script = `<script id="__frl_bridge__">
(function(){
  var FILE_RE = /\\.(pdf|zip|docx?|xlsx?|pptx?|mp4|mp3|png|jpe?g|gif|svg|webp|exe|dmg|apk)(\\?|$)/i;
  document.addEventListener('click', function(e) {
    var a = e.target && e.target.closest ? e.target.closest('a') : null;
    if (!a) return;
    var href = a.getAttribute('href') || '';
    if (!href) return;
    if (href.charAt(0) === '#') {
      // In a srcdoc frame a bare #anchor resolves against the parent URL and
      // loads the whole site inside the frame, so scroll within the page.
      e.preventDefault(); e.stopImmediatePropagation();
      var id = '';
      try { id = decodeURIComponent(href.slice(1)); } catch (err) { id = href.slice(1); }
      var el = id ? (document.getElementById(id) || document.getElementsByName(id)[0]) : null;
      if (el && el.scrollIntoView) el.scrollIntoView({ behavior: 'smooth' });
      else if (!id || id === 'top') window.scrollTo({ top: 0, behavior: 'smooth' });
      return;
    }
    if (/^(mailto|tel|sms):/i.test(href)) {
      // Opening these inside the sandboxed frame turns it into an error page,
      // so let the parent page open the mail/phone app.
      e.preventDefault(); e.stopImmediatePropagation();
      window.parent.postMessage({ type: '__open__', url: href }, '*');
      return;
    }
    if (/^(javascript|data|blob):/i.test(href)) { e.preventDefault(); return; }
    var hasDownload = a.hasAttribute('download');
    if (hasDownload || FILE_RE.test(href)) {
      e.preventDefault(); e.stopImmediatePropagation();
      window.parent.postMessage({
        type: '__download__',
        url: href,
        filename: a.getAttribute('download') || href.split('/').pop() || 'download'
      }, '*');
      return;
    }
    if (/^https?:\\/\\//i.test(href)) {
      a.setAttribute('target', '_blank');
      a.setAttribute('rel', 'noopener noreferrer');
      return;
    }
    e.preventDefault(); e.stopImmediatePropagation();
    window.parent.postMessage({ type: '__navigate__', path: href }, '*');
  }, true);
})();
</script>`;

  if (html.includes('</head>')) return html.replace('</head>', script + '</head>');
  if (html.includes('<body')) return html.replace('<body', script + '<body');
  return script + html;
}

export default function FrlProjectView() {
  const { projectId } = useParams<{ projectId: string }>();
  // Remount per project: going from one /frl/<id> to another reuses this route,
  // and the old project's HTML/state would otherwise linger and flash
  // "Project not found" while the new one loads.
  return <FrlProjectViewInner key={projectId} />;
}

function FrlProjectViewInner() {
  const { projectId } = useParams<{ projectId: string }>();
  const navigate = useNavigate();
  const { nostr } = useNostr();

  const { data: project, isLoading } = useQuery({
    queryKey: ['frl-project', projectId],
    queryFn: async (c) => {
      if (!projectId) return null;
      const signal = AbortSignal.any([c.signal, AbortSignal.timeout(5000)]);
      const events = await nostr.query(
        [{
          kinds: [36171],
          authors: [ADMIN_PUBKEY],
          '#d': [projectId],
          '#t': ['bitpopart-project'],
          limit: 1,
        }],
        { signal }
      );
      return events[0] ?? null;
    },
    enabled: !!projectId,
  });

  // The file address of this project from the last visit, so the download can
  // start right away instead of waiting for the relay to answer.
  const cachedMeta = projectId ? readProjectMeta('frl', projectId) : undefined;
  const brandSiteUrl = project?.tags.find(t => t[0] === 'brand-site')?.[1] ?? cachedMeta?.brandSiteUrl;
  const projectName = project?.tags.find(t => t[0] === 'name')?.[1] ?? cachedMeta?.name ?? 'Project';
  const projectDescription = (() => {
    if (!project) return cachedMeta?.description ?? '';
    try { return JSON.parse(project.content).description || ''; } catch { return ''; }
  })();

  // Remember the address for the next visit
  useEffect(() => {
    if (!project || !projectId) return;
    const url = project.tags.find(t => t[0] === 'brand-site')?.[1];
    if (url) writeProjectMeta('frl', projectId, { brandSiteUrl: url, name: projectName, description: projectDescription });
  }, [project, projectId, projectName, projectDescription]);

  const [fetchedHtml, setFetchedHtml] = useState<string | null>(
    () => (brandSiteUrl ? getMemoryHtml(brandSiteUrl) : null)
  );
  const [fetchingHtml, setFetchingHtml] = useState(false);
  const [retry, setRetry] = useState(0);

  useEffect(() => {
    if (!brandSiteUrl) return;
    let alive = true;
    const instant = getMemoryHtml(brandSiteUrl);
    if (instant) { setFetchedHtml(instant); return; }
    setFetchingHtml(true);
    loadSiteHtml(brandSiteUrl)
      .then(html => { if (alive) { setFetchedHtml(html); setFetchingHtml(false); } })
      .catch(() => { if (alive) setFetchingHtml(false); });
    return () => { alive = false; };
  }, [brandSiteUrl, retry]);

  // Message bridge
  useEffect(() => {
    const handler = async (e: MessageEvent) => {
      if (!e.data) return;

      if (e.data.type === '__navigate__') {
        const raw = String(e.data.path || '');
        let path = '';
        if (raw.charAt(0) === '/' && raw.charAt(1) !== '/') path = raw;
        else {
          try {
            const u = new URL(raw, window.location.origin);
            if (u.origin === window.location.origin) path = u.pathname + u.search + u.hash;
          } catch { /* ignore malformed links */ }
        }
        if (path) navigate(path);
        return;
      }

      if (e.data.type === '__open__') {
        const url = String(e.data.url || '');
        if (/^(mailto|tel|sms):/i.test(url)) window.location.href = url;
        return;
      }

      if (e.data.type === '__download__') {
        const { url, filename } = e.data as { type: string; url: string; filename: string };
        try {
          const res = await fetch(url);
          const blob = await res.blob();
          const blobUrl = URL.createObjectURL(blob);
          const a = document.createElement('a');
          a.href = blobUrl;
          a.download = filename || url.split('/').pop() || 'download';
          document.body.appendChild(a);
          a.click();
          document.body.removeChild(a);
          setTimeout(() => URL.revokeObjectURL(blobUrl), 10000);
        } catch {
          window.open(url, '_blank');
        }
      }
    };
    window.addEventListener('message', handler);
    return () => window.removeEventListener('message', handler);
  }, [navigate]);

  useSeoMeta({
    title: project || cachedMeta ? `${projectName} - POPArt.frl` : 'POPArt.frl Project',
    description: projectDescription,
  });

  // Show the page as soon as we have the HTML, even while the relay is still answering
  if (!fetchedHtml && (isLoading || fetchingHtml || !brandSiteUrl)) {
    return (
      <div className="flex-1 overflow-auto bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20">
        <div className="container mx-auto px-4 py-12">
          <Skeleton className="h-8 w-32 mb-6" />
          <Skeleton className="h-[60vh] w-full rounded-xl" />
        </div>
      </div>
    );
  }

  if (!brandSiteUrl && !isLoading) {
    return (
      <div className="flex-1 overflow-auto bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20 flex items-center justify-center">
        <div className="text-center space-y-4">
          <p className="text-muted-foreground">Project not found.</p>
          <Button variant="outline" onClick={() => navigate('/frl')}>
            <ArrowLeft className="h-4 w-4 mr-2" /> Back to POPArt.frl
          </Button>
        </div>
      </div>
    );
  }

  return (
    <div className="flex-1 flex flex-col w-full" style={{ minHeight: 0 }}>
      {fetchedHtml ? (
        <iframe
          srcDoc={injectLinkBridge(fetchedHtml)}
          title={projectName}
          className="w-full flex-1 border-0"
          sandbox="allow-scripts allow-same-origin allow-forms allow-popups allow-popups-to-escape-sandbox allow-downloads"
        />
      ) : (
        // Never load the file with src=: Blossom serves it as a download.
        <div className="flex-1 flex flex-col items-center justify-center gap-4 px-6 text-center bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20">
          <p className="text-sm font-medium text-purple-700 dark:text-purple-300">This page didn't load. Check your connection and try again.</p>
          <Button onClick={() => setRetry((n) => n + 1)}>Try again</Button>
        </div>
      )}
    </div>
  );
}
