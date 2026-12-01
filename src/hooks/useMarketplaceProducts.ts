/**
 * useMarketplaceProducts — NIP-99 (Gamma Spec) product listing hook
 *
 * Queries kind 30402 (NIP-99 classified listings) as the primary format,
 * with kind 30018 (NIP-15) as a legacy fallback. Products from both kinds
 * are merged and deduplicated by d-tag.
 *
 * Gamma Spec tags supported:
 *   - type: ["type", "simple|variable|variation", "digital|physical"]
 *   - visibility: ["visibility", "on-sale|hidden|pre-order"]
 *   - stock: ["stock", "<integer>"]
 *   - summary: ["summary", "<short desc>"]
 *   - spec: ["spec", "<key>", "<value>"] (multi)
 *   - image: ["image", "<url>", "<dims>", "<order>"] (multi)
 *   - weight: ["weight", "<value>", "<unit>"]
 *   - dim: ["dim", "<lxwxh>", "<unit>"]
 *   - shipping_option: ["shipping_option", "30406:<pubkey>:<d>"]
 */

import { useMemo } from 'react';
import { useQuery, useMutation, useQueryClient, keepPreviousData } from '@tanstack/react-query';
import { useNostr } from '@nostrify/react';
import type { NPool } from '@nostrify/nostrify';
import { useAppContext } from './useAppContext';
import type { NostrEvent } from '@nostrify/nostrify';
import { useCurrentUser } from './useCurrentUser';
import { useToast } from './useToast';
import { getAdminPubkeyHex } from '@/lib/adminUtils';

// Local storage for deleted products (prevents them from reappearing)
const DELETED_PRODUCTS_KEY = 'nostrpop_deleted_products';

function getDeletedProducts(): Set<string> {
  try {
    const stored = localStorage.getItem(DELETED_PRODUCTS_KEY);
    return new Set(stored ? JSON.parse(stored) : []);
  } catch {
    return new Set();
  }
}

function addDeletedProduct(productAddress: string) {
  const deleted = getDeletedProducts();
  deleted.add(productAddress);
  localStorage.setItem(DELETED_PRODUCTS_KEY, JSON.stringify(Array.from(deleted)));
  console.log(`📝 Stored deletion locally: ${productAddress}`);
}

// ─── Types ─────────────────────────────────────────────────────────────────────

export interface GammaShippingOptionRef {
  /** Full addressable coordinate "30406:<pubkey>:<d-tag>" */
  address: string;
  /** Optional extra cost on top of the option's base price */
  extraCost?: number;
}

export interface MarketplaceProduct {
  id: string;
  event?: NostrEvent;
  /** Which Nostr kind this product came from (30402 = NIP-99, 30018 = NIP-15) */
  sourceKind: 30402 | 30018;
  name: string;
  description: string;
  /** Markdown description (NIP-99 content field) */
  markdownContent?: string;
  images: string[];
  currency: string;
  price: number;
  discount?: number;
  /** Stock quantity from ["stock", "<n>"] tag (Gamma Spec) */
  quantity?: number;
  /** Primary category (first non-type t tag) — kept for back-compat */
  category: string;
  /** All non-type t tags */
  tags: string[];
  /** Extra keyword tags beyond the primary category */
  keyword_tags: string[];
  type: 'physical' | 'digital';
  /** Gamma Spec product sub-type: "simple" | "variable" | "variation" */
  productSubtype?: 'simple' | 'variable' | 'variation';
  /** Gamma Spec visibility */
  visibility?: 'on-sale' | 'hidden' | 'pre-order';
  /** Specs as key/value pairs — from ["spec", k, v] tags (NIP-99/Gamma) or content.specs (NIP-15) */
  specs?: Array<[string, string]>;
  /** Weight tag from Gamma Spec: ["weight", value, unit] */
  weight?: { value: string; unit: string };
  /** Dimensions tag from Gamma Spec: ["dim", "lxwxh", unit] */
  dimensions?: { dims: string; unit: string };
  /** Shipping option references (Gamma Spec kind 30406 refs) */
  shippingOptionRefs?: GammaShippingOptionRef[];
  /** Legacy NIP-15 shipping (inline cost array) */
  shipping?: Array<{ id: string; cost: number }>;
  digital_files?: string[];
  digital_file_names?: string[];
  product_url?: string;
  contact_url?: string;
  stall_id: string;
  created_at: string;
}

// ─── Parsers ───────────────────────────────────────────────────────────────────

/**
 * Parse a NIP-99 (kind 30402) event into a MarketplaceProduct.
 * Returns null if the event is missing required fields.
 */
function parseNip99Event(event: NostrEvent): MarketplaceProduct | null {
  try {
    const getTag = (name: string) => event.tags.find(([t]) => t === name)?.[1];
    const getAllTags = (name: string) => event.tags.filter(([t]) => t === name);

    const dTag = getTag('d');
    const title = getTag('title');
    if (!dTag || !title) return null;

    // Price tag: ["price", "<amount>", "<currency>"]
    const priceTag = event.tags.find(([t]) => t === 'price');
    const price = priceTag ? Number(priceTag[1]) : 0;
    const currency = priceTag?.[2]?.toUpperCase() || 'USD';

    // Type tag: ["type", "simple|variable|variation", "digital|physical"]
    const typeTag = event.tags.find(([t]) => t === 'type');
    const productSubtype = (typeTag?.[1] as 'simple' | 'variable' | 'variation') || 'simple';
    const format = typeTag?.[2] || 'digital';
    const type: 'physical' | 'digital' = format === 'physical' ? 'physical' : 'digital';

    // Visibility tag
    const visibility = (getTag('visibility') as 'on-sale' | 'hidden' | 'pre-order') || 'on-sale';

    // Stock tag (Gamma Spec uses "stock", NIP-99 also allows it)
    const stockStr = getTag('stock');
    const quantity = stockStr !== undefined ? Number(stockStr) : undefined;

    // Category / keyword tags
    const tTags = getAllTags('t').map(([, v]) => v).filter(Boolean);
    const categoryTags = tTags.filter(tag => !['digital', 'physical'].includes(tag));
    const mainCategory = categoryTags[0] || 'Other';
    const keywordTags = categoryTags.slice(1);

    // Images: ["image", "<url>", "<dims>", "<order>"]
    // Sort by optional order field (3rd element), fall back to declaration order
    const imageTags = getAllTags('image')
      .map(([, url, , orderStr]) => ({ url, order: orderStr ? Number(orderStr) : Infinity }))
      .filter(({ url }) => !!url)
      .sort((a, b) => a.order - b.order)
      .map(({ url }) => url);

    // Spec tags: ["spec", "<key>", "<value>"]
    const specs: Array<[string, string]> = getAllTags('spec')
      .filter(t => t[1] && t[2])
      .map(([, k, v]) => [k, v]);

    // Weight tag: ["weight", "<value>", "<unit>"]
    const weightTag = event.tags.find(([t]) => t === 'weight');
    const weight = weightTag?.[1] && weightTag?.[2]
      ? { value: weightTag[1], unit: weightTag[2] }
      : undefined;

    // Dim tag: ["dim", "<lxwxh>", "<unit>"]
    const dimTag = event.tags.find(([t]) => t === 'dim');
    const dimensions = dimTag?.[1] && dimTag?.[2]
      ? { dims: dimTag[1], unit: dimTag[2] }
      : undefined;

    // Shipping option refs: ["shipping_option", "30406:<pubkey>:<d>", "<extra-cost>?"]
    const shippingOptionRefs: GammaShippingOptionRef[] = getAllTags('shipping_option')
      .filter(t => t[1])
      .map(([, address, extraCostStr]) => ({
        address,
        extraCost: extraCostStr ? Number(extraCostStr) : undefined,
      }));

    // Summary tag as fallback description
    const summary = getTag('summary') || '';
    const description = event.content
      ? event.content.replace(/^##.*$/m, '').replace(/\*\*.*?\*\*/g, '').trim().slice(0, 500)
      : summary;

    // Contact / product URLs
    const contactUrl = getTag('r') || getTag('contact') || undefined;

    // Status tag — map "sold" to out-of-stock; treat explicit "deleted" as gone
    const status = getTag('status');
    if (status === 'deleted') return null;
    const effectiveQuantity = status === 'sold' ? 0 : quantity;

    // Discount from custom tag (not in NIP-99 spec but BitPopArt extension)
    const discountStr = getTag('discount');
    const discount = discountStr ? Number(discountStr) : undefined;

    // Digital files (BitPopArt extension tag): ["file", "<name>", "<url>"]
    const fileTags = getAllTags('file').filter(t => t[1] && t[2]);

    return {
      id: dTag,
      event,
      sourceKind: 30402,
      name: title,
      description: description || summary,
      markdownContent: event.content || undefined,
      images: imageTags,
      currency,
      price,
      discount: discount && discount > 0 ? discount : undefined,
      quantity: effectiveQuantity,
      category: mainCategory,
      tags: categoryTags,
      keyword_tags: keywordTags,
      type,
      productSubtype,
      visibility,
      specs: specs.length > 0 ? specs : undefined,
      weight,
      dimensions,
      shippingOptionRefs: shippingOptionRefs.length > 0 ? shippingOptionRefs : undefined,
      shipping: [],
      digital_files: fileTags.map(t => t[2]),
      digital_file_names: fileTags.map(t => t[1]),
      contact_url: contactUrl,
      stall_id: 'default',
      created_at: new Date(event.created_at * 1000).toISOString(),
    };
  } catch (error) {
    console.warn('Failed to parse NIP-99 event:', error);
    return null;
  }
}

/**
 * Parse a NIP-15 (kind 30018) event into a MarketplaceProduct.
 * This is the legacy fallback parser.
 */
function parseNip15Event(event: NostrEvent): MarketplaceProduct | null {
  try {
    const content = JSON.parse(event.content || '{}');
    const dTag = event.tags.find(([name]) => name === 'd')?.[1] || content.id;
    const titleTag = event.tags.find(([name]) => name === 'title')?.[1];
    const nameTag = event.tags.find(([name]) => name === 'name')?.[1];
    const priceTag = event.tags.find(([name]) => name === 'price')?.[1];
    const discountTag = event.tags.find(([name]) => name === 'discount')?.[1];
    const imageTags = event.tags
      .filter(([name]) => name === 'image' || name === 'thumb')
      .map(([, value]) => value)
      .filter(Boolean);
    const categoryTags = event.tags.filter(([name]) => name === 't').map(([, value]) => value);
    const name = content.name || titleTag || nameTag || 'Untitled product';
    const price = Number(content.price ?? priceTag ?? 0);
    const discount = content.discount !== undefined
      ? Number(content.discount)
      : discountTag ? Number(discountTag) : undefined;

    // NIP-15 legacy status tag — treat explicit "deleted" as gone
    const statusTag = event.tags.find(([name]) => name === 'status')?.[1];
    if (statusTag === 'deleted') return null;

    if (!dTag || !name) return null;

    const isDigital = categoryTags.includes('digital');
    const isPhysical = categoryTags.includes('physical');
    const type: 'physical' | 'digital' = isDigital ? 'digital' : isPhysical ? 'physical' : 'physical';
    const productTags = categoryTags.filter(tag => !['digital', 'physical'].includes(tag));
    const mainCategory = productTags[0] || 'Other';
    const keywordTags = productTags.slice(1);

    // Parse spec tags: ["spec", "<key>", "<value>"] (some NIP-15 events use this too)
    const specTags = event.tags.filter(([t]) => t === 'spec').filter(t => t[1] && t[2]);
    const specs: Array<[string, string]> = specTags.length > 0
      ? specTags.map(([, k, v]) => [k, v])
      : (content.specs || []);

    return {
      id: dTag,
      event,
      sourceKind: 30018,
      name,
      description: content.description || event.tags.find(([tagName]) => tagName === 'summary')?.[1] || '',
      images: Array.isArray(content.images) && content.images.length > 0 ? content.images : imageTags,
      currency: content.currency || event.tags.find(([tagName]) => tagName === 'currency')?.[1] || 'USD',
      price,
      discount: discount && discount > 0 ? discount : undefined,
      quantity: content.quantity,
      category: mainCategory,
      tags: productTags,
      keyword_tags: keywordTags,
      type,
      productSubtype: 'simple',
      visibility: 'on-sale',
      specs: specs.length > 0 ? specs : undefined,
      shipping: content.shipping || [],
      digital_files: content.digital_files || [],
      digital_file_names: content.digital_file_names || [],
      product_url: content.product_url,
      contact_url: content.contact_url,
      stall_id: content.stall_id || 'default',
      created_at: new Date(event.created_at * 1000).toISOString(),
    };
  } catch (error) {
    console.warn('Failed to parse NIP-15 event:', error);
    return null;
  }
}

// ─── Relay helpers ─────────────────────────────────────────────────────────────

/**
 * Ask every read relay on its own and merge what comes back.
 *
 * The shared pool answers as soon as the first relay says "done" (plus a short
 * grace period), so which products you saw depended on which relay was fastest.
 * Here each relay is queried separately: we wait for all of them, but stop
 * `graceMs` after the first one has answered so one slow relay can't hold the
 * shop back. Relays that fail or time out are simply skipped.
 */
async function queryAllRelays(
  nostr: NPool,
  relays: string[],
  filters: Parameters<NPool['query']>[0],
  parentSignal: AbortSignal,
  { perRelayMs = 6000, graceMs = 2500 } = {},
): Promise<NostrEvent[]> {
  const byId = new Map<string, NostrEvent>();
  const stop = new AbortController();
  const signal = AbortSignal.any([parentSignal, stop.signal, AbortSignal.timeout(perRelayMs)]);
  let firstAnswerAt = 0;

  const tasks = relays.map(async (url) => {
    try {
      const events = await nostr.relay(url).query(filters, { signal });
      for (const e of events) byId.set(e.id, e);
      if (!firstAnswerAt) firstAnswerAt = Date.now();
    } catch {
      // unreachable / AUTH-gated relay: ignore, the others carry on
    }
  });

  await new Promise<void>((resolve) => {
    const timer = setInterval(() => {
      if (firstAnswerAt && Date.now() - firstAnswerAt > graceMs) {
        clearInterval(timer);
        resolve();
      }
    }, 150);
    Promise.allSettled(tasks).then(() => {
      clearInterval(timer);
      resolve();
    });
  });

  stop.abort();
  return [...byId.values()];
}

function readRelayList(relayUrl: string, presets?: Array<{ url: string; read?: boolean }>): string[] {
  const urls = new Set<string>([relayUrl]);
  for (const r of presets ?? []) if (r.read !== false) urls.add(r.url);
  return [...urls];
}

const dTagOf = (e: NostrEvent): string | undefined => {
  const d = e.tags.find(([t]) => t === 'd')?.[1];
  if (d) return d;
  if (e.kind === 30018) {
    try { return JSON.parse(e.content || '{}').id; } catch { return undefined; }
  }
  return undefined;
};

/** Newest event wins (ties broken by id so every relay combination agrees). */
const isNewer = (a: NostrEvent, b: NostrEvent) =>
  a.created_at > b.created_at || (a.created_at === b.created_at && a.id > b.id);

/**
 * Turn raw relay events into the product list. Pure, so it also runs on the
 * cached events at startup.
 */
function buildProducts(events: NostrEvent[]): MarketplaceProduct[] {
  // Legacy ecards were once published as 30402; they are never shop products.
  const isEcard = (e: NostrEvent) => e.tags.some(([name, value]) => name === 't' && value === 'ecard');

  // 1. Latest version per listing (kind + d-tag)
  const latest = new Map<string, NostrEvent>();
  for (const e of events) {
    if ((e.kind !== 30402 && e.kind !== 30018) || isEcard(e)) continue;
    const d = dTagOf(e);
    if (!d) continue;
    const key = `${e.kind}:${d}`;
    const cur = latest.get(key);
    if (!cur || isNewer(e, cur)) latest.set(key, e);
  }

  // 2. Deletions: a delete only removes versions that existed when it was
  //    published, so a product re-published afterwards comes back.
  const deletedAt = new Map<string, number>();
  for (const e of events) {
    if (e.kind !== 5) continue;
    for (const [name, address] of e.tags) {
      if (name === 'a' && address && (address.startsWith('30402:') || address.startsWith('30018:'))) {
        deletedAt.set(address, Math.max(deletedAt.get(address) ?? 0, e.created_at));
      }
    }
  }
  const locallyDeleted = getDeletedProducts();

  const isDeleted = (e: NostrEvent, d: string) => {
    const address = `${e.kind}:${e.pubkey}:${d}`;
    const at = deletedAt.get(address);
    if (at !== undefined) return at >= e.created_at;
    return locallyDeleted.has(address);
  };

  // 3. Parse. NIP-99 wins over NIP-15 when both exist for the same d-tag.
  const seen = new Set<string>();
  const products: MarketplaceProduct[] = [];
  const ordered = [...latest.values()].sort((a, b) => (a.kind === b.kind ? 0 : a.kind === 30402 ? -1 : 1));
  for (const e of ordered) {
    const d = dTagOf(e)!;
    if (seen.has(d) || isDeleted(e, d)) continue;
    const product = e.kind === 30402 ? parseNip99Event(e) : parseNip15Event(e);
    if (product) {
      products.push(product);
      seen.add(d);
    }
  }

  return products.sort((a, b) => new Date(b.created_at).getTime() - new Date(a.created_at).getTime());
}

// ─── Persistent cache (shop opens instantly, then refreshes quietly) ───────────

const CACHE_KEY = 'marketplace-events-cache-v2';
const CACHE_MAX_EVENTS = 600;

interface EventCache { savedAt: number; admin: string; events: NostrEvent[] }

function readCache(admin: string): EventCache | null {
  try {
    const raw = localStorage.getItem(CACHE_KEY);
    if (!raw) return null;
    const parsed = JSON.parse(raw) as EventCache;
    if (parsed.admin !== admin || !Array.isArray(parsed.events)) return null;
    return parsed;
  } catch {
    return null;
  }
}

function writeCache(admin: string, events: NostrEvent[]) {
  try {
    // Keep only what buildProducts needs: newest version of each listing + deletions
    const keep = events
      .filter((e) => e.kind === 5 || e.kind === 30402 || e.kind === 30018)
      .sort((a, b) => b.created_at - a.created_at)
      .slice(0, CACHE_MAX_EVENTS);
    localStorage.setItem(CACHE_KEY, JSON.stringify({ savedAt: Date.now(), admin, events: keep } satisfies EventCache));
  } catch {
    // storage full / unavailable: the shop just loads from the relays as before
  }
}

// ─── Main hook ─────────────────────────────────────────────────────────────────

const PRODUCTS_STALE_MS = 60_000;

export function useMarketplaceProducts(category?: string) {
  const { nostr } = useNostr();
  const { config, presetRelays } = useAppContext();
  const { user: _user } = useCurrentUser();
  const adminPubkey = getAdminPubkeyHex();

  const cached = useMemo(() => (adminPubkey ? readCache(adminPubkey) : null), [adminPubkey]);

  const query = useQuery({
    queryKey: ['marketplace-products', config.relayUrl],
    queryFn: async (c) => {
      const relays = readRelayList(config.relayUrl, presetRelays);

      // Listings and deletions for the shop owner, in one request per relay
      const events = await queryAllRelays(
        nostr,
        relays,
        [
          { kinds: [30402, 30018], authors: [adminPubkey], limit: 500 },
          { kinds: [5], authors: [adminPubkey], limit: 500 },
        ],
        c.signal,
      );

      // Every relay failed (offline?): keep showing what we already have
      if (events.length === 0) {
        const fallback = readCache(adminPubkey);
        if (fallback) return buildProducts(fallback.events);
        throw new Error('No relay returned any products');
      }

      // Merge with the cached events so a relay that is missing a product
      // can't make it vanish; newest-version logic in buildProducts resolves
      // duplicates, and cached events never override a newer one.
      const previous = readCache(adminPubkey)?.events ?? [];
      const merged = new Map<string, NostrEvent>();
      for (const e of [...previous, ...events]) merged.set(e.id, e);
      const all = [...merged.values()];
      writeCache(adminPubkey, all);
      return buildProducts(all);
    },
    enabled: !!adminPubkey,
    // Paint from the cache right away; the query then refreshes in the background
    initialData: cached ? () => buildProducts(cached.events) : undefined,
    initialDataUpdatedAt: cached?.savedAt,
    placeholderData: keepPreviousData,
    staleTime: PRODUCTS_STALE_MS,
    refetchInterval: 120_000,
    refetchOnWindowFocus: true,
    retry: 1,
  });

  // Apply category filter client-side
  const filteredData = useMemo(() => {
    if (!query.data) return query.data;
    if (!category) return query.data;
    return query.data.filter(p => p.category.toLowerCase() === category.toLowerCase());
  }, [query.data, category]);

  return { ...query, data: filteredData };
}

// ─── Single product hook ───────────────────────────────────────────────────────

export function useMarketplaceProduct(productId: string) {
  const { nostr } = useNostr();
  const { config, presetRelays } = useAppContext();
  const queryClient = useQueryClient();
  const adminPubkey = getAdminPubkeyHex();

  return useQuery({
    queryKey: ['marketplace-product', productId, config.relayUrl],
    queryFn: async (c) => {
      // Only the shop owner's listings count: without `authors`, anyone could
      // publish a product with the same d-tag and have it shown here.
      const events = await queryAllRelays(
        nostr,
        readRelayList(config.relayUrl, presetRelays),
        [
          { kinds: [30402, 30018], authors: [adminPubkey], '#d': [productId], limit: 10 },
          { kinds: [5], authors: [adminPubkey], limit: 500 },
        ],
        c.signal,
        { perRelayMs: 6000, graceMs: 1500 },
      );

      const product = buildProducts(events).find((p) => p.id === productId);
      if (!product) {
        const deleted = events.some((e) => e.kind === 5 && e.tags.some(([n, v]) => n === 'a' && v?.endsWith(`:${productId}`)));
        throw new Error(deleted ? 'Product has been deleted' : 'Product not found');
      }
      return product;
    },
    enabled: !!productId && !!adminPubkey,
    // Show the product instantly when the shop list already has it
    initialData: () => {
      const lists = queryClient.getQueriesData<MarketplaceProduct[]>({ queryKey: ['marketplace-products'] });
      for (const [, list] of lists) {
        const hit = list?.find((p) => p.id === productId);
        if (hit) return hit;
      }
      const cached = adminPubkey ? readCache(adminPubkey) : null;
      return cached ? buildProducts(cached.events).find((p) => p.id === productId) : undefined;
    },
    staleTime: 30_000,
    retry: 2,
  });
}

// ─── Delete hook ───────────────────────────────────────────────────────────────

export function useDeleteProduct() {
  const { nostr } = useNostr();
  const { user } = useCurrentUser();
  const { toast } = useToast();
  const queryClient = useQueryClient();

  return useMutation({
    mutationFn: async (productId: string) => {
      if (!user) throw new Error('User must be logged in to delete products');

      // Try to delete both NIP-99 and NIP-15 versions
      const addresses = [
        `30402:${user.pubkey}:${productId}`,
        `30018:${user.pubkey}:${productId}`,
      ];

      const deletionEvent = {
        kind: 5,
        content: 'Product deleted',
        tags: addresses.map(addr => ['a', addr]),
        created_at: Math.floor(Date.now() / 1000),
      };

      const signedEvent = await user.signer.signEvent(deletionEvent);
      await nostr.event(signedEvent, { signal: AbortSignal.timeout(5000) });

      // Store both addresses locally
      addresses.forEach(addr => addDeletedProduct(addr));

      return { productId, addresses, deletionEvent: signedEvent };
    },
    onSuccess: (data) => {
      toast({
        title: 'Product Deleted',
        description: 'The product has been permanently deleted.',
      });

      queryClient.setQueriesData(
        { queryKey: ['marketplace-products'] },
        (oldData: MarketplaceProduct[] | undefined) => {
          if (!oldData || !Array.isArray(oldData)) return oldData;
          return oldData.filter((product: MarketplaceProduct) => {
            const kindPrefix = product.sourceKind === 30402 ? '30402' : '30018';
            const addr = `${kindPrefix}:${product.event?.pubkey}:${product.id}`;
            return !data.addresses.includes(addr);
          });
        }
      );

      queryClient.removeQueries({ queryKey: ['marketplace-product', data.productId] });
      queryClient.cancelQueries({ queryKey: ['marketplace-products'] });
    },
    onError: (error) => {
      console.error('Failed to delete product:', error);
      toast({
        title: 'Delete Failed',
        description: 'Failed to delete the product. Please try again.',
        variant: 'destructive',
      });
    },
  });
}
