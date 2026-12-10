import { useEffect, useRef, useState } from 'react';
import { useSeoMeta } from '@unhead/react';

/**
 * Zapicon Pins — the BitPopArt Zapicon pin promo page at bitpopart.com/pins,
 * shown inline under the site Layout so the bitpopart.com menu and footer
 * stay visible, exactly like /tcg and /zapwall.
 *
 * The page is a self-contained static site shipped at /pins-app/index.html
 * (fonts and images are embedded, no external requests). It runs unchanged
 * in a same-origin, auto-height iframe: the page scrolls with the site
 * instead of showing its own scrollbars.
 */
export default function Pins() {
  const frameRef = useRef<HTMLIFrameElement>(null);
  const [height, setHeight] = useState(900);

  useSeoMeta({
    title: 'Zapicon Pins & Magnets | BitPopArt',
    description:
      'Zapicon pins by BitPopArt: little lightning-bolt Bitcoin grins for your bag, jacket or cap. No NFC tag, no app, just fun.',
    ogTitle: 'Zapicon Pins & Magnets | BitPopArt',
    ogDescription:
      'Zapicon pins by BitPopArt. Fun pins for your bag or clothes. No NFC tag, just fun.',
    ogImage: 'https://bitpopart.com/bitpopart-logo.png',
  });

  useEffect(() => {
    const frame = frameRef.current;
    if (!frame) return;

    const measure = () => {
      const body = frame.contentDocument?.body;
      if (!body) return;
      // Measure the BODY only: documentElement.scrollHeight never reports
      // below the iframe's own viewport, so the frame could never shrink back.
      const h = Math.max(body.scrollHeight, 600);
      setHeight((prev) => (Math.abs(prev - h) > 4 ? h : prev));
    };

    let ro: ResizeObserver | undefined;
    const onLoad = () => {
      measure();
      const body = frame.contentDocument?.body;
      if (body) {
        try {
          ro = new ResizeObserver(() => measure());
          ro.observe(body);
        } catch {
          // older browsers: the interval below still covers height changes
        }
      }
    };

    frame.addEventListener('load', onLoad);
    const interval = setInterval(measure, 2000); // image loads change the height after load
    window.addEventListener('resize', measure);

    return () => {
      frame.removeEventListener('load', onLoad);
      window.removeEventListener('resize', measure);
      clearInterval(interval);
      ro?.disconnect();
    };
  }, []);

  return (
    <div className="w-full" style={{ backgroundColor: '#62d5e0' }}>
      <h1 className="sr-only">BitPopArt Zapicon pins and magnets, fun pins for your bag or clothes and magnets for your fridge</h1>
      <iframe
        ref={frameRef}
        src="/pins-app/"
        title="BitPopArt Zapicon Pins"
        className="w-full border-0 block"
        style={{ height }}
      />
    </div>
  );
}
