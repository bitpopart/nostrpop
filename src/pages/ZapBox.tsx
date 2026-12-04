import { useEffect, useRef, useState } from 'react';
import { useSeoMeta } from '@unhead/react';

/**
 * ZapBox — the ZapBox zap device page: the live screen preview plus the USB
 * firmware flasher, shown inline under the site Layout so the bitpopart.com
 * menu and footer stay visible, like every other page.
 *
 * The page itself is a self-contained static site at /zapbox-app/index.html
 * (public/zapbox-app/). It runs in a same-origin, auto-height iframe, exactly
 * like /zapper. The USB flasher (/zapbox-app/flash/) is shown the same way at
 * /zapbox/flash, so the site menu stays visible; opening the static flasher URL
 * directly redirects there (Web Serial: Chrome, Edge or Opera on a computer). The firmware source is in firmware/zapbox/, the compiled files in
 * public/zapbox-app/firmware/<version>/ with their SHA-256 in versions.json.
 */
export default function ZapBox({
  src = '/zapbox-app/',
  heading = 'ZapBox: a Nostr zap box',
}: {
  src?: string;
  heading?: string;
} = {}) {
  const frameRef = useRef<HTMLIFrameElement>(null);
  const [height, setHeight] = useState(900);

  useSeoMeta({
    title: 'ZapBox — a Nostr zap box | BitPopArt',
    description:
      'ZapBox lights up, plays a sound and shows a happy face when you get zapped on Nostr. Try the screens in your browser and install the firmware over USB.',
    ogTitle: 'ZapBox — a Nostr zap box',
    ogDescription:
      'A little box that celebrates every zap. Preview the screens and flash the firmware from your browser.',
    ogImage: 'https://bitpopart.com/zapbox-app/icon-512.png',
  });

  useEffect(() => {
    const frame = frameRef.current;
    if (!frame) return;

    const measure = () => {
      const doc = frame.contentDocument;
      const body = doc?.body;
      if (!body || !doc) return;
      const h = Math.max(
        body.scrollHeight,
        doc.documentElement ? doc.documentElement.scrollHeight : 0,
        700,
      );
      setHeight((prev) => (Math.abs(prev - h) > 4 ? h : prev));
    };

    const onLoad = () => {
      measure();
      const doc = frame.contentDocument;
      if (doc?.body) {
        try {
          const ro = new ResizeObserver(() => measure());
          ro.observe(doc.body);
          // keep it reachable for cleanup
          (frame as HTMLIFrameElement & { __zapboxRO?: ResizeObserver }).__zapboxRO = ro;
        } catch {
          // older browsers — the interval below still covers height changes
        }
      }
    };

    frame.addEventListener('load', onLoad);
    // Safety net: the app's language/device tabs change the height after load.
    const interval = setInterval(measure, 2000);
    window.addEventListener('resize', measure);

    return () => {
      frame.removeEventListener('load', onLoad);
      window.removeEventListener('resize', measure);
      clearInterval(interval);
      (frame as HTMLIFrameElement & { __zapboxRO?: ResizeObserver }).__zapboxRO?.disconnect();
    };
  }, []);

  return (
    <div className="w-full" style={{ backgroundColor: '#050506' }}>
      <h1 className="sr-only">{heading}</h1>
      <iframe
        ref={frameRef}
        src={src}
        allow="serial; usb"
        title="ZapBox — a Nostr zap box"
        className="w-full border-0 block"
        style={{ height }}
      />
    </div>
  );
}
