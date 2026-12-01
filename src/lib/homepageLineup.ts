/**
 * The product lineup grid on the homepage (above the photo tiles).
 *
 * The defaults below are what visitors see until the admin saves changes in
 * Admin → Homepage Settings → Lineup. Saved items are matched by id, so a new
 * default product shows up on its own without wiping the admin's edits.
 */

export type LineupCategory = 'zap' | 'build' | 'collect';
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
};

export const DEFAULT_LINEUP_ITEMS: LineupItem[] = [
  { id: 'bitbot', name: 'BITBOT', sub: 'MINIBIT', category: 'build', blurb: 'Pocket-size 3D DIY bot. Print it, build it, give it a brain.', url: '/bitbot', target: 'same', enabled: true, order: 0, wide: true },
  { id: 'zapper', name: 'Zapper', category: 'zap', blurb: 'Mini desk zapper. Lights up when sats land.', url: '/zapper', target: 'same', enabled: true, order: 1 },
  { id: 'zapwall', name: 'ZAPWALL', category: 'zap', blurb: 'Live zap wall for your studio, shop or stream.', url: '', target: 'same', enabled: true, order: 2 },
  { id: 'zapbox', name: 'ZapBox', category: 'zap', blurb: 'Little box, big bolt. Zap in, print out.', url: '', target: 'same', enabled: true, order: 3 },
  { id: 'zapicons', name: 'Zapicons', category: 'zap', blurb: 'Tiny ghost icons for every zap.', url: '', target: 'same', enabled: true, order: 4 },
  { id: 'toons', name: 'TOONS eye', category: 'build', blurb: 'A keychain eye that watches your keys.', url: 'https://poptoons.fun', target: 'new', enabled: true, order: 5 },
  { id: 'powout', name: 'POWout', category: 'build', blurb: 'Pocket power with a Bitcoin attitude.', url: '', target: 'same', enabled: true, order: 6 },
  { id: 'justb', name: 'Just-B', sub: 'COLLECTIBLES', category: 'collect', blurb: '21 B-characters. Blind boxes and card game.', url: '/b', target: 'same', enabled: true, order: 7 },
  { id: 'pins', name: 'PINs', category: 'collect', blurb: 'Enamel pins. Stick them everywhere.', url: '/pins', target: 'same', enabled: true, order: 8 },
  { id: 'nfc', name: 'NFC Tags', category: 'collect', blurb: 'Tap a tag, open the art.', url: '/nfc', target: 'same', enabled: true, order: 9 },
  { id: 'magnets', name: 'Magnets', category: 'collect', blurb: 'Zap icons that stick to your fridge.', url: '', target: 'same', enabled: true, order: 10 },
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
  const savedItems = Array.isArray(saved.items) ? saved.items : [];
  const known = new Set(savedItems.map((i) => i.id));
  const maxOrder = savedItems.reduce((m, i) => Math.max(m, i.order ?? 0), -1);
  const missing = DEFAULT_LINEUP_ITEMS
    .filter((d) => !known.has(d.id))
    .map((d, i) => ({ ...d, order: maxOrder + 1 + i }));
  const items = [...savedItems, ...missing].sort((a, b) => (a.order ?? 0) - (b.order ?? 0));
  return {
    enabled: saved.enabled ?? true,
    showSoonCard: saved.showSoonCard ?? true,
    items,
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
