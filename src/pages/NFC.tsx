import { useEffect, useRef, useState } from 'react';
import { useSeoMeta } from '@unhead/react';

/**
 * NFC Keychains — the BitPopArt NFC tag promo page at bitpopart.com/nfc,
 * shown inline under the site Layout so the bitpopart.com menu and footer
 * stay visible, exactly like /tcg and /zapwall.
 *
 * The page is a self-contained static site shipped at /nfc-app/index.html
 * (fonts and images are embedded, no external requests). It runs unchanged
 * in a same-origin, auto-height iframe: the page scrolls with the site
 * instead of showing its own scrollbars.
 */
export default function NFC() {
  const frameRef = useRef<HTMLIFrameElement>(null);
  const [height, setHeight] = useState(900);

  useSeoMeta({
    title: 'NFC Keychains | BitPopArt',
    description:
      'Pop art you can tap. 3D printed NFC keychains by BitPopArt: hold your phone to the back and a link, Nostr profile or Lightning address pops up. Chip died? Pop the lid and swap it.',
    ogTitle: 'NFC Keychains | BitPopArt',
    ogDescription:
      'Pop art you can tap. 3D printed NFC keychains with a swappable NFC sticker, by BitPopArt.',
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
    <div className="w-full" style={{ backgroundColor: '#111111' }}>
      <h1 className="sr-only">BitPopArt NFC keychains, pop art you can tap</h1>
      <iframe
        ref={frameRef}
        src="/nfc-app/"
        title="BitPopArt NFC Keychains"
        className="w-full border-0 block"
        style={{ height }}
      />
    </div>
  );
}
