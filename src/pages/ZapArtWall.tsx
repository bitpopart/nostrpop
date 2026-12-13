import { useEffect, useRef, useState } from 'react';
import { useSeoMeta } from '@unhead/react';

/**
 * ZapArtWall: zap and print art display page with the USB firmware installer,
 * shown inline under the site Layout. Static site in public/zapartwall-app/,
 * firmware source in firmware/zapartwall/ (built by CI).
 */
export default function ZapArtWall({
  src = '/zapartwall-app/',
  heading = 'ZapArtWall: zap and print art display',
}: {
  src?: string;
  heading?: string;
} = {}) {
  const frameRef = useRef<HTMLIFrameElement>(null);
  const [height, setHeight] = useState(900);

  useSeoMeta({
    title: 'ZapArtWall: zap and print art display | BitPopArt',
    description:
      'Show your art on a 7 inch touch display. Let people zap the artist or an artwork over Lightning, or zap and print. Install the firmware over USB from your browser.',
    ogTitle: 'ZapArtWall: zap and print art display',
    ogDescription:
      'A 7 inch art display with Lightning zaps and zap and print.',
    ogImage: 'https://bitpopart.com/zapartwall-app/icon-512.png',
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
          (frame as HTMLIFrameElement & { __zapartwallRO?: ResizeObserver }).__zapartwallRO = ro;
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
      (frame as HTMLIFrameElement & { __zapartwallRO?: ResizeObserver }).__zapartwallRO?.disconnect();
    };
  }, []);

  return (
    <div className="w-full" style={{ backgroundColor: '#050506' }}>
      <h1 className="sr-only">{heading}</h1>
      <iframe
        ref={frameRef}
        src={`${src}?t=${Math.floor(Date.now() / 60000)}`}
        allow="serial; usb"
        title="ZapArtWall installer"
        className="w-full border-0 block"
        style={{ height }}
      />
    </div>
  );
}
