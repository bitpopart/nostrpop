import { useEffect } from 'react';
import { useQuery, useQueryClient } from '@tanstack/react-query';
import { useNostr } from '@nostrify/react';
import { getAdminPubkeyHex } from '@/lib/adminUtils';
import type { LineupSettings } from '@/lib/homepageLineup';

export type BannerStyle = 'orange' | 'blue' | 'green' | 'red' | 'purple' | 'dark';

export interface SiteBanner {
  id: string;
  label: string;          // display name for the admin UI
  text: string;           // message shown in the banner
  url?: string;           // optional CTA link
  urlLabel?: string;      // CTA button label
  style: BannerStyle;
  enabled: boolean;       // currently active
}

export interface HomepageButton {
  id: string;
  label: string;
  url: string;
  variant: 'primary' | 'outline' | 'accent';
  /** Lucide icon name to show on the button. Falls back to variant default when omitted. */
  icon?: string;
  /** If set, this button appears between the section with this id and the next */
  afterSectionId?: string | null;
  /** True = shown in the top hero button row */
  isHero?: boolean;
  order: number;
}

export interface HomepageSection {
  id: string;
  title: string;
  subtitle: string;
  icon: string;
  enabled: boolean;
  order: number;
}

export interface GridTile {
  id: string;
  /** Direct image URL shown as the tile */
  imageUrl: string;
  /** Internal route or external URL the tile links to */
  linkUrl: string;
  /** Optional accessible alt text */
  alt?: string;
  /** Display order */
  order: number;
  /** Optional discount percentage to show as a badge (e.g. 20 = "-20%") */
  discount?: number;
}

export type HomepageView = 'gallery' | 'grid' | 'progress';

export interface HomepageSettings {
  sections: HomepageSection[];
  buttons: HomepageButton[];
  banners?: SiteBanner[];
  /** Which view is shown by default when the homepage loads */
  defaultView?: HomepageView;
  /** Tiles shown in the photo-grid view */
  gridTiles?: GridTile[];
  /** Product lineup grid above the thumbnails (admin: Homepage Settings → Lineup) */
  lineup?: LineupSettings;
}

// The last good settings are kept in this browser so the tile grid can draw
// at once on a repeat visit instead of waiting for the relays every time.
const SETTINGS_CACHE_KEY = 'homepage-settings-cache-v1';
function readSettingsCache(): HomepageSettings | undefined {
  try {
    const raw = localStorage.getItem(SETTINGS_CACHE_KEY);
    return raw ? (JSON.parse(raw) as HomepageSettings) : undefined;
  } catch {
    return undefined;
  }
}
function writeSettingsCache(settings: HomepageSettings) {
  try {
    localStorage.setItem(SETTINGS_CACHE_KEY, JSON.stringify(settings));
  } catch {
    // storage full or blocked: the site works without the cache
  }
}

const DEFAULT_SECTIONS: HomepageSection[] = [
  {
    id: 'nostr-projects',
    title: 'Nostr Projects',
    subtitle: 'Join collaborative art - Select an image & pay in sats',
    icon: 'Users',
    enabled: false, // Disabled by default
    order: 0,
  },
  {
    id: 'art',
    title: 'Art',
    subtitle: 'Browse artwork gallery',
    icon: 'Palette',
    enabled: true,
    order: 1,
  },
  {
    id: 'projects',
    title: 'Projects',
    subtitle: 'By BitPopArt',
    icon: 'FolderKanban',
    enabled: true,
    order: 2,
  },
  {
    id: 'cards',
    title: 'Cards',
    subtitle: 'Send a positive vibe to someone',
    icon: 'CreditCard',
    enabled: true,
    order: 3,
  },
  {
    id: 'free-downloads',
    title: 'Free Downloads',
    subtitle: 'Wallpapers, GIFs & Animations — all free',
    icon: 'Download',
    enabled: true,
    order: 4,
  },
  {
    id: 'shop',
    title: 'Shop',
    subtitle: 'Buy exclusive Bitcoin pop art — pay with Lightning ⚡',
    icon: 'ShoppingCart',
    enabled: true,
    order: 5,
  },
  {
    id: 'news',
    title: 'Nostr News',
    subtitle: 'Latest updates and articles',
    icon: 'Rss',
    enabled: true,
    order: 6,
  },
  {
    id: 'pages',
    title: 'Pages',
    subtitle: 'Explore custom content',
    icon: 'FileText',
    enabled: false,
    order: 7,
  },
];

const DEFAULT_BUTTONS: HomepageButton[] = [];

export function useHomepageSettings() {
  const { nostr } = useNostr();
  const adminPubkey = getAdminPubkeyHex();
  const queryClient = useQueryClient();

  const query = useQuery<HomepageSettings>({
    queryKey: ['homepage-settings-public', adminPubkey],
    queryFn: async (c) => {
      const signal = AbortSignal.any([c.signal, AbortSignal.timeout(5000)]);
      
      try {
        const events = await nostr.query([{
          kinds: [30078],
          authors: [adminPubkey],
          '#d': ['com.bitpopart.homepage-settings'],
          limit: 1,
        }], { signal });

        if (events.length > 0 && events[0].content) {
          try {
            // Relays may return different versions of the settings (each relay
            // honours limit:1 with its own newest). NPool does not sort, so
            // pick the newest by created_at instead of arrival order.
            const parsed = JSON.parse(
              [...events].sort((a, b) => b.created_at - a.created_at)[0].content,
            );
            console.log('[useHomepageSettings] Loaded settings from Nostr:', parsed);

            // Handle both old format (array) and new format (object with sections + buttons)
            let sections: HomepageSection[];
            let buttons: HomepageButton[];

            let defaultView: HomepageView | undefined;
            let gridTiles: GridTile[] | undefined;
            let lineup: LineupSettings | undefined;

            if (Array.isArray(parsed)) {
              // Legacy format: just sections array
              sections = parsed as HomepageSection[];
              buttons = DEFAULT_BUTTONS;
            } else if (parsed && typeof parsed === 'object' && 'sections' in parsed) {
              const p = parsed as HomepageSettings;
              sections = p.sections || [];
              buttons = p.buttons || DEFAULT_BUTTONS;
              defaultView = p.defaultView ?? 'grid';
              gridTiles = p.gridTiles;
              lineup = p.lineup;
            } else {
              sections = DEFAULT_SECTIONS;
              buttons = DEFAULT_BUTTONS;
            }

            // Merge: keep saved sections, then splice in any DEFAULT sections not yet
            // saved at their intended default position (not just appended at the end).
            const savedIds = new Set(sections.map(s => s.id));
            const merged = [...sections];

            for (const def of DEFAULT_SECTIONS) {
              if (savedIds.has(def.id)) continue;

              const defaultOrder = DEFAULT_SECTIONS.map(s => s.id);
              const defPos = defaultOrder.indexOf(def.id);
              const followingIds = defaultOrder.slice(defPos + 1);
              const insertBeforeIdx = merged.findIndex(s => followingIds.includes(s.id));

              if (insertBeforeIdx !== -1) {
                const beforeOrder = merged[insertBeforeIdx].order;
                const prevOrder = insertBeforeIdx > 0 ? merged[insertBeforeIdx - 1].order : beforeOrder - 2;
                merged.splice(insertBeforeIdx, 0, {
                  ...def,
                  order: (prevOrder + beforeOrder) / 2,
                });
              } else {
                const maxOrder = merged.reduce((m, s) => Math.max(m, s.order), -1);
                merged.push({ ...def, order: maxOrder + 1 });
              }
            }

            const result = {
              sections: merged.sort((a, b) => a.order - b.order),
              buttons: buttons.sort((a, b) => a.order - b.order),
              defaultView,
              gridTiles: (gridTiles || []).sort((a, b) => a.order - b.order),
              lineup,
            } as HomepageSettings;
            writeSettingsCache(result);
            return result;
          } catch (e) {
            console.error('[useHomepageSettings] Failed to parse settings from Nostr:', e);
          }
        }
      } catch (error) {
        console.error('[useHomepageSettings] Failed to fetch settings:', error);
      }
      
      return {
        sections: DEFAULT_SECTIONS.sort((a, b) => a.order - b.order),
        buttons: DEFAULT_BUTTONS,
        defaultView: 'grid',
        gridTiles: [],
      } as HomepageSettings;
    },
    enabled: !!adminPubkey,
    placeholderData: readSettingsCache,
    // Cache settings so the home page isn't blank on every cold start while
    // the relay responds. Admin edits still appear immediately because the
    // 'homepage-settings-updated' event below invalidates this query.
    staleTime: 5 * 60_000,
    gcTime: 30 * 60_000,
  });

  // Listen for custom events from admin settings to refetch immediately
  useEffect(() => {
    const handleSettingsUpdate = () => {
      console.log('[useHomepageSettings] Received settings update event, invalidating cache and refetching...');
      queryClient.invalidateQueries({ queryKey: ['homepage-settings-public', adminPubkey] });
    };

    window.addEventListener('homepage-settings-updated', handleSettingsUpdate);
    return () => window.removeEventListener('homepage-settings-updated', handleSettingsUpdate);
  }, [queryClient, adminPubkey]);

  return query;
}
