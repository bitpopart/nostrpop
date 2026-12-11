/**
 * The product lineup grid on the homepage (above the photo tiles).
 *
 * The defaults below are what visitors see until the admin saves changes in
 * Admin → Homepage Settings → Lineup. Saved items are matched by id, so a new
 * default product shows up on its own without wiping the admin's edits.
 */

export type LineupCategory = 'zap' | 'build' | 'collect' | 'art' | 'media' | 'games' | 'merch';
export type LineupTarget = 'same' | 'new';

export interface LineupItem {
  /** Stable id, also the icon file name: /lineup/<id>.svg */
  id: string;
  /** Pixel-font name shown next to the category chip */
  name: string;
  /** Optional small line under the name (for example COLLECTIBLES) */
  sub?: string;
  category: LineupCategory;
  /** One short line under the name */
  blurb: string;
  /** Empty = no link yet (card shows "Link soon" and is not clickable) */
  url: string;
  /** 'same' opens in the site itself, 'new' opens a new tab */
  target: LineupTarget;
  enabled: boolean;
  order: number;
  /** Optional custom image. Falls back to /lineup/<id>.svg */
  imageUrl?: string;
  /** Span two columns on large screens (the featured card) */
  wide?: boolean;
}

export interface LineupSettings {
  /** Master switch for the whole block */
  enabled: boolean;
  /** Show the dashed "More drops on the way" card at the end */
  showSoonCard: boolean;
  items: LineupItem[];
}

export const CATEGORY_LABEL: Record<LineupCategory, string> = {
  zap: 'Zap',
  build: 'Build',
  collect: 'Collect',
  art: 'ART',
  media: 'MEDIA',
  games: 'Games',
  merch: 'Merch',
};

export const DEFAULT_LINEUP_ITEMS: LineupItem[] = [
  { id: 'bitbot', name: 'BITBOT', sub: 'MINIBIT', category: 'build', blurb: 'Pocket-size 3D DIY bot. Print it, build it, give it a brain.', url: '/bitbot', target: 'same', enabled: true, order: 0, wide: true },
  { id: 'popartlove', name: 'POPart Love', category: 'art', blurb: 'Pop art with love. Go see the art.', url: 'https://www.popart.love', target: 'new', enabled: true, order: 1 },
  { id: 'zapper', name: 'Zapper', category: 'zap', blurb: 'Mini desk zapper. Lights up when sats land.', url: '/zapper', target: 'same', enabled: true, order: 2 },
  { id: 'zapwall', name: 'ArtZapWall', category: 'zap', blurb: 'Live zap wall for your studio, shop or stream.', url: 'https://bitpopart.com/zapartwall', target: 'same', enabled: true, order: 3 },
  { id: 'zapbox', name: 'ZapBox', category: 'zap', blurb: 'Little box, big bolt. Zap in, print out.', url: 'https://bitpopart.com/zapbox', target: 'same', enabled: true, order: 4 },
  { id: 'zapicons', name: 'Zapicons', category: 'zap', blurb: 'Tiny ghost icons for every zap.', url: '', target: 'same', enabled: true, order: 5 },
  { id: 'toons', name: 'TOONS eye', category: 'build', blurb: 'A keychain eye that watches your keys.', url: 'https://poptoons.fun', target: 'new', enabled: true, order: 6 },
  { id: 'powout', name: 'POWout', category: 'build', blurb: 'Pocket power with a Bitcoin attitude.', url: '', target: 'same', enabled: true, order: 7 },
  { id: 'justb', name: 'Just-B', sub: '3D COLLECTIBLES', category: 'collect', blurb: "A 3D collection of B's in a mystery box", url: '/b', target: 'same', enabled: true, order: 8 },
  { id: 'pins', name: 'PINs', category: 'collect', blurb: 'Enamel pins. Stick them everywhere.', url: '/pins', target: 'same', enabled: true, order: 9 },
  { id: 'nfc', name: 'NFC Tags', category: 'collect', blurb: 'Tap a tag, open the art.', url: '/nfc', target: 'same', enabled: true, order: 10 },
  { id: 'magnets', name: 'Magnets', category: 'collect', blurb: 'Zap icons that stick to your fridge.', url: '', target: 'same', enabled: true, order: 11 },
  { id: 'popmag', name: 'PopMag', category: 'media', blurb: 'The digital pop art magazine. 21 pages of fun.', url: '/magazine', target: 'same', enabled: true, order: 12 },
  { id: 'cards', name: 'Cards', category: 'collect', blurb: 'Pop art trading cards. Collect them all.', url: 'https://bitpopart.com/tcg', target: 'same', enabled: true, order: 13 },
  { id: 'games', name: 'Games', category: 'games', blurb: 'Browser games with a pop art bite. Press start.', url: '/games', target: 'same', enabled: true, order: 14 },
  { id: 'shop', name: 'Shop', category: 'merch', blurb: 'Wear the pop art. Tees and more.', url: '/shop', target: 'same', enabled: true, order: 15 },
  { id: 'studio', name: 'Studio', category: 'media', blurb: 'Behind the scenes of the pop art studio.', url: 'https://bitpopart.com/studio', target: 'same', enabled: true, order: 16 },
  { id: 'print', name: 'Print', category: 'media', blurb: 'Pop art on paper. Print it your way.', url: 'https://bitpopart.com/print', target: 'same', enabled: true, order: 17 },
  { id: 'events', name: 'Events', category: 'art', blurb: 'Pop-ups and shows. Come say hi.', url: 'https://bitpopart.com/popup', target: 'same', enabled: true, order: 18 },
  { id: 'nostr', name: 'Nostr', category: 'media', blurb: 'Your keys, your rules. Start here.', url: 'https://bitpopart.com/nostr', target: 'same', enabled: true, order: 19 },
];

export const DEFAULT_LINEUP: LineupSettings = {
  enabled: true,
  showSoonCard: true,
  items: DEFAULT_LINEUP_ITEMS,
};

/**
 * Combine saved settings with the defaults. Saved items win by id; defaults the
 * admin has never saved are appended so new products appear automatically.
 */
export function resolveLineup(saved?: Partial<LineupSettings> | null): LineupSettings {
  if (!saved) return DEFAULT_LINEUP;
  // An earlier default of PopMag (ART family, no link) may have been saved with the lineup.
  // Drop that untouched copy so the current default (MEDIA, /magazine, last) takes its place.
  const savedItems = (Array.isArray(saved.items) ? saved.items : [])
    .filter((i) => !(i.id === 'popmag' && i.name === 'Pop Mag' && i.category === 'art' && !i.url));
  // Swap the untouched earlier Just-B texts for the current default
  const OLD_JUSTB = ['21 B-characters. Blind boxes and card game.', '3D collectibles. 21 B make a 3D collection.'];
  const refreshed = savedItems.map((i) => {
    // ZapBox had no link yet: fill it in unless the admin set one
    if (i.id === 'zapbox') return i.url ? i : { ...i, url: 'https://bitpopart.com/zapbox' };
    if (i.id === 'zapwall') return { ...i, name: i.name === 'ZAPWALL' ? 'ArtZapWall' : i.name, url: i.url || 'https://bitpopart.com/zapartwall' };
    if (i.id !== 'justb') return i;
    return {
      ...i,
      blurb: OLD_JUSTB.includes(i.blurb) ? "A 3D collection of B's in a mystery box" : i.blurb,
      sub: i.sub === 'COLLECTIBLES' ? '3D COLLECTIBLES' : i.sub,
    };
  });
  const items = [...refreshed].sort((a, b) => (a.order ?? 0) - (b.order ?? 0));
  const known = new Set(items.map((i) => i.id));
  DEFAULT_LINEUP_ITEMS.forEach((d, idx) => {
    if (known.has(d.id)) return;
    // Slot a new default in right after the default that precedes it, if that one exists
    let at = items.length;
    for (let j = idx - 1; j >= 0; j--) {
      const pos = items.findIndex((i) => i.id === DEFAULT_LINEUP_ITEMS[j].id);
      if (pos >= 0) { at = pos + 1; break; }
    }
    items.splice(at, 0, d);
    known.add(d.id);
  });
  return {
    enabled: saved.enabled ?? true,
    showSoonCard: saved.showSoonCard ?? true,
    items: items.map((it, i) => ({ ...it, order: i })),
  };
}

/** Where the card should go: a path inside the site, or an outside address. */
export function resolveLineupLink(url: string): { kind: 'internal'; to: string } | { kind: 'external'; href: string } | null {
  const raw = url.trim();
  if (!raw) return null;
  if (raw.startsWith('/')) return { kind: 'internal', to: raw };
  try {
    const u = new URL(raw);
    if (u.hostname === 'bitpopart.com' || u.hostname === 'www.bitpopart.com') {
      return { kind: 'internal', to: (u.pathname + u.search + u.hash) || '/' };
    }
    if (u.protocol === 'http:' || u.protocol === 'https:') return { kind: 'external', href: u.toString() };
  } catch {
    // not a valid address: treat as no link
  }
  return null;
}

export function lineupImage(item: LineupItem): string {
  return item.imageUrl?.trim() || `/lineup/${item.id}.svg`;
}
