import { useSeoMeta } from '@unhead/react';
import { Link } from 'react-router-dom';
import { useState, useEffect, useRef } from 'react';
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card';
import { Button } from '@/components/ui/button';
import { Badge } from '@/components/ui/badge';
import { Skeleton } from '@/components/ui/skeleton';

import { useAuthor } from '@/hooks/useAuthor';
import { useThumbnailUrl } from '@/hooks/useThumbnailUrl';
import { useLatestAdminNotes } from '@/hooks/useAdminNotes';
import { useLatestCards } from '@/hooks/useLatestCards';
import { useArtworks } from '@/hooks/useArtworks';
import { useFeaturedProjects } from '@/hooks/useProjects';
import { useThemeColors } from '@/hooks/useThemeColors';
import { useHomepageSettings } from '@/hooks/useHomepageSettings';
import { ProductLineup } from '@/components/home/ProductLineup';
import { useBitPopArtPosts, useFeaturedBitPopArtPosts } from '@/hooks/useBitPopArtPosts';
import { useAppMedia } from '@/hooks/useAppContent';
import { useAnimations } from '@/hooks/useAnimations';
import { useMarketplaceProducts } from '@/hooks/useMarketplaceProducts';
import { genUserName } from '@/lib/genUserName';
import { RelaySelector } from '@/components/RelaySelector';

import { getFirstImage, stripImagesFromContent } from '@/lib/extractImages';
import { formatPrice } from '@/lib/artTypes';
import {
  MessageSquare,
  Calendar,
  ArrowRight,
  Sparkles,
  Gift,
  Rss,
  CreditCard,
  Palette,
  ShoppingCart,
  Eye,
  FolderKanban,
  Users,
  Zap,
  FileText,
  MapPin,
  Heart,
  Download,
  Image as ImageIcon,
  Clapperboard,
  Play,
  ExternalLink,
  Star,
  Music,
  Camera,
  Globe,
  Brush,
  Pencil,
  Wand2,
  LayoutGrid,
  Printer,
  Frame,
  Tag,
  Ticket,
  BookOpen,
  Layers,
  Trophy,
  Rocket,
  Coffee,
  Bike,
  Newspaper,
  PenTool,
  Paintbrush,
  Aperture,
  Video,
  Mail,
  Bell,
  Bookmark,
  Share,
  Package,
  Gamepad2,
  Award,
} from 'lucide-react';
import type { NostrEvent, NostrMetadata } from '@nostrify/nostrify';
import type { ArtworkData } from '@/lib/artTypes';
import { ArtProgressGrid } from '@/components/ArtProgressGrid';
import type { HomepageButton, GridTile, HomepageView } from '@/hooks/useHomepageSettings';
import { nip19 } from 'nostr-tools';

// Banner: Love PopArt — Open App icon, "Join the community" only
const ADMIN_NPUB = 'npub1gwa27rpgum8mr9d30msg8cv7kwj2lhav2nvmdwh3wqnsa5vnudxqlta2sz';
const ADMIN_HEX = nip19.decode(ADMIN_NPUB).data as string;

function NoteThumbnail({ event }: { event: NostrEvent }) {
  const author = useAuthor(event.pubkey);
  const metadata: NostrMetadata | undefined = author.data?.metadata;

  const displayName = metadata?.name ?? genUserName(event.pubkey);
  const profileImage = metadata?.picture;
  const createdAt = new Date(event.created_at * 1000);

  // Extract first image from the note
  const firstImage = getFirstImage(event.content, event.tags);

  // Get clean text content without images
  const cleanContent = stripImagesFromContent(event.content);
  const preview = cleanContent.length > 100
    ? cleanContent.substring(0, 100) + '...'
    : cleanContent;

  return (
    <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden">
      {/* Note Image Thumbnail */}
      {firstImage && (
        <div className="aspect-video relative overflow-hidden">
          <img
            src={firstImage.url}
            alt={firstImage.alt || 'Note image'}
            className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
            onError={(e) => {
              // Hide image if it fails to load
              const container = e.currentTarget.parentElement;
              if (container) {
                container.style.display = 'none';
              }
            }}
          />
          <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
        </div>
      )}

      <CardHeader className="pb-3">
        <div className="flex items-center space-x-3">
          <div className="flex-shrink-0">
            {profileImage ? (
              <img
                src={profileImage}
                alt={displayName}
                className="h-10 w-10 rounded-full object-cover"
              />
            ) : (
              <div className="h-10 w-10 rounded-full bg-gradient-to-r from-purple-500 to-pink-500 flex items-center justify-center">
                <MessageSquare className="h-5 w-5 text-white" />
              </div>
            )}
          </div>
          <div className="flex-1 min-w-0">
            <div className="flex items-center space-x-2">
              <CardTitle className="text-sm font-semibold truncate">
                {displayName}
              </CardTitle>
              <Badge variant="secondary" className="text-xs">
                Admin
              </Badge>
            </div>
            <div className="flex items-center space-x-1 text-xs text-muted-foreground">
              <Calendar className="h-3 w-3" />
              <span>{createdAt.toLocaleDateString()}</span>
            </div>
          </div>
        </div>
      </CardHeader>
      <CardContent className="pt-0">
        {preview && (
          <div className="text-sm text-gray-600 dark:text-gray-300 mb-3 line-clamp-3">
            {preview}
          </div>
        )}
        <div className="flex items-center text-purple-600 group-hover:text-purple-700 transition-colors">
          <span className="text-xs font-medium">Read more</span>
          <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
        </div>
      </CardContent>
    </Card>
  );
}



interface CardData {
  id: string;
  title: string;
  description: string;
  category: string;
  images?: string[];
  created_at: string;
  event: NostrEvent;
}

function CardThumbnail({ card }: { card: CardData }) {
  const createdAt = new Date(card.created_at);

  return (
    <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden">
      {/* Card Image */}
      {card.images && card.images.length > 0 ? (
        <div className="aspect-video relative overflow-hidden">
          <img
            src={card.images[0]}
            alt={card.title}
            className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
            onError={(e) => {
              // Show placeholder if image fails to load
              const placeholder = e.currentTarget.parentElement!.querySelector('.image-placeholder');
              if (placeholder) {
                e.currentTarget.style.display = 'none';
                (placeholder as HTMLElement).style.display = 'flex';
              }
            }}
          />
          <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
          {/* Fallback placeholder (hidden by default) */}
          <div className="image-placeholder absolute inset-0 bg-gradient-to-br from-pink-100 via-purple-100 to-indigo-100 dark:from-pink-900/20 dark:via-purple-900/20 dark:to-indigo-900/20 hidden items-center justify-center">
            <CreditCard className="h-12 w-12 text-pink-400 dark:text-pink-500" />
          </div>
        </div>
      ) : (
        <div className="aspect-video relative overflow-hidden bg-gradient-to-br from-pink-100 via-purple-100 to-indigo-100 dark:from-pink-900/20 dark:via-purple-900/20 dark:to-indigo-900/20 flex items-center justify-center">
          <CreditCard className="h-12 w-12 text-pink-400 dark:text-pink-500" />
        </div>
      )}

      <CardHeader className="pb-3">
        <div className="flex items-center space-x-2">
          <CreditCard className="h-4 w-4 text-pink-600" />
          <CardTitle className="text-sm font-semibold truncate">
            {card.title}
          </CardTitle>
          {card.category && (
            <Badge variant="outline" className="text-xs">
              {card.category}
            </Badge>
          )}
        </div>
        <div className="flex items-center space-x-1 text-xs text-muted-foreground">
          <Calendar className="h-3 w-3" />
          <span>{createdAt.toLocaleDateString()}</span>
        </div>
      </CardHeader>
      <CardContent className="pt-0">
        <div className="text-sm text-gray-600 dark:text-gray-300 mb-3">
          {card.description.substring(0, 80)}...
        </div>
        <div className="flex items-center text-pink-600 group-hover:text-pink-700 transition-colors">
          <span className="text-xs font-medium">View card</span>
          <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
        </div>
      </CardContent>
    </Card>
  );
}

function ArtworkThumbnail({ artwork }: { artwork: ArtworkData }) {
  const author = useAuthor(artwork.artist_pubkey);
  const metadata: NostrMetadata | undefined = author.data?.metadata;
  const artistName = metadata?.name ?? genUserName(artwork.artist_pubkey);

  const isForSale = artwork.sale_type === 'fixed';
  const isAuction = artwork.sale_type === 'auction';
  const isSold = artwork.sale_type === 'sold';

  const getSaleInfo = () => {
    if (isSold) return { label: 'Sold', color: 'text-green-600', icon: Eye };
    if (isForSale) return { label: 'For Sale', color: 'text-blue-600', icon: ShoppingCart };
    if (isAuction) return { label: 'Auction', color: 'text-red-600', icon: ShoppingCart };
    return { label: 'View', color: 'text-orange-600', icon: Eye };
  };

  const saleInfo = getSaleInfo();
  const SaleIcon = saleInfo.icon;

  return (
    <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden">
      {/* Artwork Image */}
      {artwork.images && artwork.images.length > 0 ? (
        <div className="aspect-square relative overflow-hidden">
          <img
            src={artwork.images[0]}
            alt={artwork.title}
            className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
            onError={(e) => {
              // Show placeholder if image fails to load
              const placeholder = e.currentTarget.parentElement!.querySelector('.image-placeholder');
              if (placeholder) {
                e.currentTarget.style.display = 'none';
                (placeholder as HTMLElement).style.display = 'flex';
              }
            }}
          />
          <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
          {/* Sale Type Badge */}
          <div className="absolute top-3 left-3">
            <Badge variant={isSold ? "secondary" : isForSale ? "default" : isAuction ? "destructive" : "outline"} className="flex items-center space-x-1">
              <SaleIcon className="w-3 h-3" />
              <span className="text-xs font-medium">{saleInfo.label}</span>
            </Badge>
          </div>
          {/* Fallback placeholder (hidden by default) */}
          <div className="image-placeholder absolute inset-0 bg-gradient-to-br from-purple-100 via-pink-100 to-indigo-100 dark:from-purple-900/20 dark:via-pink-900/20 dark:to-indigo-900/20 hidden items-center justify-center">
            <Palette className="h-12 w-12 text-orange-400 dark:text-orange-500" />
          </div>
        </div>
      ) : (
        <div className="aspect-square relative overflow-hidden bg-gradient-to-br from-orange-100 via-pink-100 to-yellow-100 dark:from-orange-900/20 dark:via-pink-900/20 dark:to-yellow-900/20 flex items-center justify-center">
          <Palette className="h-12 w-12 text-orange-400 dark:text-orange-500" />
        </div>
      )}

      <CardHeader className="pb-3">
        <div className="flex items-center space-x-2">
          <Palette className="h-4 w-4 text-orange-600" />
          <CardTitle className="text-sm font-semibold truncate">
            {artwork.title}
          </CardTitle>
        </div>
        <div className="flex items-center justify-between">
          <div className="flex items-center space-x-1 text-xs text-muted-foreground">
            <span>by {artistName}</span>
          </div>
          {artwork.price && artwork.currency && (
            <div className="text-xs font-medium">
              {formatPrice(artwork.price, artwork.currency)}
            </div>
          )}
        </div>
      </CardHeader>
      <CardContent className="pt-0">
        <div className="text-sm text-gray-600 dark:text-gray-300 mb-3 line-clamp-2">
          {artwork.description.substring(0, 80)}...
        </div>
        <div className={`flex items-center ${saleInfo.color} group-hover:opacity-80 transition-colors`}>
          <span className="text-xs font-medium">{saleInfo.label === 'View' ? 'View artwork' : saleInfo.label}</span>
          <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
        </div>
      </CardContent>
    </Card>
  );
}

interface ShopProduct {
  id: string;
  name: string;
  description: string;
  images: string[];
  price: number;
  currency: string;
  discount?: number;
  type: 'physical' | 'digital';
  category: string;
}

function ShopProductThumbnail({ product }: { product: ShopProduct }) {
  const hasDiscount = product.discount && product.discount > 0;
  const discountedPrice = hasDiscount ? product.price * (1 - product.discount! / 100) : null;
  const displayPrice = discountedPrice ?? product.price;

  return (
    <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden h-full flex flex-col">
      {/* Product Image */}
      <div className="relative aspect-square overflow-hidden bg-gray-100 dark:bg-gray-700 flex-shrink-0">
        {product.images && product.images.length > 0 ? (
          <img
            src={product.images[0]}
            alt={product.name}
            className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
            onError={(e) => {
              const container = e.currentTarget.parentElement;
              if (container) container.style.background = 'linear-gradient(135deg, #fde68a, #fca5a5)';
              e.currentTarget.style.display = 'none';
            }}
          />
        ) : (
          <div className="w-full h-full bg-gradient-to-br from-orange-100 to-pink-100 dark:from-orange-900/20 dark:to-pink-900/20 flex items-center justify-center">
            <ShoppingCart className="h-10 w-10 text-orange-300" />
          </div>
        )}

        {/* Discount badge */}
        {hasDiscount && (
          <div className="absolute top-2 right-2 z-10">
            <span className="text-xs font-bold bg-orange-500 text-white px-2 py-1 rounded-full shadow-md">
              -{product.discount}%
            </span>
          </div>
        )}

        {/* Product type badge */}
        <div className="absolute top-2 left-2 z-10">
          <Badge variant={product.type === 'digital' ? 'default' : 'secondary'} className="text-[10px] px-1.5 py-0.5">
            {product.type === 'digital' ? (
              <><Download className="w-2.5 h-2.5 mr-0.5" />Digital</>
            ) : (
              <><Package className="w-2.5 h-2.5 mr-0.5" />Physical</>
            )}
          </Badge>
        </div>

        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
      </div>

      {/* Info */}
      <div className="p-3 flex flex-col gap-1.5 flex-1">
        <p className="text-sm font-semibold line-clamp-2 leading-tight group-hover:text-orange-600 dark:group-hover:text-orange-400 transition-colors">
          {product.name}
        </p>

        {/* Price */}
        <div className="mt-auto">
          {hasDiscount && (
            <span className="text-xs line-through text-muted-foreground mr-1">
              ${product.price.toFixed(2)}
            </span>
          )}
          <span className="text-sm font-bold text-green-600 dark:text-green-400">
            ${displayPrice.toFixed(2)}
          </span>
        </div>

        <div className="flex items-center text-orange-600 group-hover:text-orange-700 transition-colors mt-1">
          <span className="text-xs font-medium">View product</span>
          <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
        </div>
      </div>
    </Card>
  );
}

/** Lookup map for named icons used in button settings */
const BUTTON_ICON_COMPONENTS: Record<string, React.ComponentType<{ className?: string }>> = {
  Sparkles,
  Wand2,
  Brush,
  Pencil,
  Palette,
  Image: ImageIcon,
  Camera,
  Clapperboard,
  Play,
  Music,
  ShoppingCart,
  Gift,
  Star,
  Heart,
  Zap,
  Globe,
  MapPin,
  Users,
  Download,
  Rss,
  FolderKanban,
  FileText,
  CreditCard,
  ArrowRight,
  ExternalLink,
  Printer,
  Frame,
  Tag,
  Ticket,
  BookOpen,
  Layers,
  Trophy,
  Rocket,
  Coffee,
  Bike,
  Newspaper,
  PenTool,
  Paintbrush,
  Aperture,
  Video,
  Mail,
  Bell,
  Bookmark,
  Share,
};

/** Default icons per variant when no explicit icon is set */
function getDefaultIcon(variant: HomepageButton['variant']): React.ComponentType<{ className?: string }> | null {
  if (variant === 'primary') return Sparkles;
  if (variant === 'accent') return MapPin;
  return Gift;
}

function DynamicButton({
  btn,
  size = 'default',
  mobileIconOnly = false,
  mobileShowLabel = false,
}: {
  btn: HomepageButton;
  size?: 'default' | 'lg' | 'sm';
  /** Hide label on mobile, icon-only square button */
  mobileIconOnly?: boolean;
  /** Keep label visible on mobile even when mobileIconOnly is set (for important buttons like Nostr) */
  mobileShowLabel?: boolean;
}) {
  const isExternal = btn.url.startsWith('http://') || btn.url.startsWith('https://');

  const variantProps = btn.variant === 'primary'
    ? { variant: 'default' as const }
    : btn.variant === 'accent'
    ? { variant: 'outline' as const }
    : { variant: 'outline' as const };

  const accentClass = btn.variant === 'accent'
    ? 'border-orange-300 hover:bg-orange-50 dark:border-orange-700 dark:hover:bg-orange-900/20'
    : '';

  const primaryStyle = btn.variant === 'primary' ? { style: { background: 'linear-gradient(135deg, #ec4899, #8b5cf6)', border: 'none' } } : {};

  const ResolvedIcon: React.ComponentType<{ className?: string }> | null =
    btn.icon && BUTTON_ICON_COMPONENTS[btn.icon]
      ? BUTTON_ICON_COMPONENTS[btn.icon]
      : getDefaultIcon(btn.variant);

  const accentIconClass = btn.variant === 'accent' && !btn.icon
    ? 'text-orange-600 dark:text-orange-400'
    : '';

  // Mobile sizing:
  // - mobileShowLabel: compact pill (auto width) with icon + short label
  // - mobileIconOnly: square icon-only
  // - neither: normal full button
  const mobileClass = mobileIconOnly && !mobileShowLabel
    ? 'w-12 h-12 p-0 sm:w-auto sm:h-auto sm:px-4 sm:py-2'
    : mobileIconOnly && mobileShowLabel
    ? 'px-3 h-12 sm:px-4 sm:h-auto'
    : '';

  // What to render as label
  const labelNode = mobileIconOnly && !mobileShowLabel
    ? <span className="hidden sm:inline">{btn.label}</span>
    : btn.label;

  if (isExternal) {
    return (
      <Button size={size} {...variantProps} className={`rounded-full ${accentClass} ${mobileClass}`} {...primaryStyle} title={btn.label} asChild>
        <a href={btn.url} target="_blank" rel="noopener noreferrer" className="flex items-center gap-1.5">
          {ResolvedIcon && <ResolvedIcon className={`h-5 w-5 sm:h-4 sm:w-4 flex-shrink-0 ${accentIconClass}`} />}
          {labelNode}
          <ExternalLink className="hidden sm:inline h-3 w-3 opacity-60" />
        </a>
      </Button>
    );
  }

  return (
    <Button size={size} {...variantProps} className={`rounded-full ${accentClass} ${mobileClass}`} {...primaryStyle} title={btn.label} asChild>
      <Link to={btn.url} className="flex items-center gap-1.5">
        {ResolvedIcon && <ResolvedIcon className={`h-5 w-5 sm:h-4 sm:w-4 flex-shrink-0 ${accentIconClass}`} />}
        {labelNode}
      </Link>
    </Button>
  );
}

function InterSectionButtons({ buttons }: { buttons: HomepageButton[] }) {
  if (!buttons || buttons.length === 0) return null;
  return (
    <div className="flex flex-wrap justify-center gap-3 mb-6 -mt-4">
      {buttons.map(btn => (
        <DynamicButton key={btn.id} btn={btn} size="default" />
      ))}
    </div>
  );
}

/**
 * Manifest of build-time static previews for animated-GIF grid tiles
 * (generated by tools/gen-tile-previews.mjs at every deploy). Maps the tile's
 * original GIF URL → a small first-frame JPEG served from this same origin.
 *
 * Animated-GIF tiles are usually multi-megabyte originals. The thumbnail
 * proxy (wsrv.nl) has to download+decode the whole source before it can serve
 * even one resized frame, so it stalls for minutes and the tile stays a gray
 * skeleton — the recurring "homepage thumbs don't appear" bug. Local previews
 * load instantly, need no third party, and are content-addressed (sha256 of
 * the URL) so they cache forever.
 */
let tilePreviewManifestPromise: Promise<Record<string, string> | null> | null =
  null;

function loadTilePreviewManifest(): Promise<Record<string, string> | null> {
  if (!tilePreviewManifestPromise) {
    tilePreviewManifestPromise = fetch('/tiles/manifest.json', {
      cache: 'no-store',
    })
      .then((r) => (r.ok ? r.json() : null))
      .catch(() => null);
    // A failed/vacant manifest must not wedge the promise forever.
    tilePreviewManifestPromise.finally(() => {
      tilePreviewManifestPromise = null;
    });
  }
  return tilePreviewManifestPromise;
}

/**
 * Resolve a GIF tile URL to its local static preview path. `resolved` flips
 * true once the manifest has been consulted (so the tile knows a missing
 * preview is final and can fall back to the original GIF instead of waiting).
 */
function useGifTilePreview(imageUrl: string): { resolved: boolean; path: string | null } {
  const [state, setState] = useState<{ resolved: boolean; path: string | null }>({
    resolved: false,
    path: null,
  });

  useEffect(() => {
    let alive = true;
    setState({ resolved: false, path: null });
    if (!/\.gif(\?|$)/i.test(imageUrl)) {
      setState({ resolved: true, path: null });
      return;
    }
    loadTilePreviewManifest().then((manifest) => {
      if (!alive) return;
      setState({
        resolved: true,
        path: manifest ? (manifest[imageUrl] ?? null) : null,
      });
    });
    return () => {
      alive = false;
    };
  }, [imageUrl]);

  return state;
}

/**
 * Pure image grid — no text, tiles link to their destination.
 *
 * Tile source priority:
 *   1. GIF tiles: the build-time local first-frame preview when one exists
 *      (`/tiles/...jpg`). No proxy — the proxy cannot resize large GIFs.
 *   2. Everything else: the thumbnail proxy (wsrv.nl), which serves small
 *      WebP thumbnails instead of the full-size original.
 *   3. The original image URL as last resort for both, when the proxy or
 *      preview fails or is unavailable.
 * The 6s proxy hang guard keeps a stalled proxy from leaving tiles as
 * permanent gray skeletons.
 */
function PhotoGridTile({ tile, priority = false }: { tile: GridTile; priority?: boolean }) {
  const thumbnail = useThumbnailUrl();
  const proxiedSrc = thumbnail(tile.imageUrl, 400);
  const isGif = /\.gif(\?|$)/i.test(tile.imageUrl);
  const { resolved: manifestResolved, path: gifPreview } = useGifTilePreview(tile.imageUrl);

  // GIF tiles render no src until the manifest resolves (a moment), so a
  // multi-MB original is never downloaded just to check for a preview.
  const [src, setSrc] = useState<string>(() => (isGif ? '' : proxiedSrc));
  const [loaded, setLoaded] = useState(false);
  const [errored, setErrored] = useState(false);

  // Once the manifest resolves, pin each GIF tile to its local preview, or
  // to the original GIF when the build shipped no preview for it.
  useEffect(() => {
    if (!isGif || !manifestResolved) return;
    const target = gifPreview ?? tile.imageUrl;
    setSrc((prev) => (prev === target ? prev : target));
  }, [isGif, manifestResolved, gifPreview, tile.imageUrl]);

  // If the source URL ever changes, restart the load state.
  useEffect(() => {
    setLoaded(false);
    setErrored(false);
  }, [src]);

  // Non-GIF tiles: when the configured proxy changes (settings edit), restart
  // from the new proxied URL instead of keeping a stale/errored source.
  useEffect(() => {
    if (isGif) return;
    setSrc(proxiedSrc);
  }, [isGif, proxiedSrc]);

  // Proxy hang guard (non-GIF tiles): the proxied thumbnail should load in
  // well under a couple of seconds on any healthy connection. If it hasn't
  // by the deadline, switch to the original image URL — a working tile is
  // worth more than a lighter download that never arrives.
  useEffect(() => {
    if (isGif || loaded || errored || src !== proxiedSrc) return;
    const timer = setTimeout(() => setSrc(tile.imageUrl), 3500);
    return () => clearTimeout(timer);
  }, [isGif, loaded, errored, src, proxiedSrc, tile.imageUrl]);

  const handleImageError = () => {
    if (src !== tile.imageUrl) {
      // Proxied thumbnail or local preview failed — try the original image
      // directly before giving up.
      setSrc(tile.imageUrl);
      return;
    }
    setErrored(true);
  };

  return (
    <div className="relative aspect-square overflow-hidden bg-gray-200 dark:bg-gray-800 group">
      {/* Skeleton shown until the image has actually downloaded */}
      {!loaded && !errored && (
        <Skeleton className="absolute inset-0 h-full w-full" />
      )}
      {/* Muted placeholder when even the original image fails to load */}
      {errored && (
        <div className="absolute inset-0 flex items-center justify-center">
          <ImageIcon className="h-8 w-8 text-gray-400 dark:text-gray-600" />
        </div>
      )}
      <img
        src={src || undefined}
        alt={tile.alt || ''}
        className={`w-full h-full object-cover transition-all duration-300 group-hover:scale-105 ${
          loaded ? 'opacity-100' : 'opacity-0'
        }`}
        loading={priority ? 'eager' : 'lazy'}
        decoding="async"
        // @ts-expect-error fetchpriority is valid HTML but missing from this React version's types
        fetchpriority={priority ? 'high' : 'auto'}
        ref={(el) => {
          if (el?.complete && el.naturalWidth > 0 && !loaded) setLoaded(true);
        }}
        onLoad={() => setLoaded(true)}
        onError={handleImageError}
      />
      {/* subtle overlay on hover */}
      <div className="absolute inset-0 bg-black/0 group-hover:bg-black/20 transition-colors duration-200" />
      {/* Discount badge */}
      {tile.discount && tile.discount > 0 && (
        <div className="absolute top-1 right-1 z-10">
          <span className="text-[10px] font-bold bg-orange-500 text-white px-1.5 py-0.5 rounded-full shadow leading-none">
            -{tile.discount}%
          </span>
        </div>
      )}
    </div>
  );
}

/**
 * Resolve a tile link to an in-app route, or null when it points at a
 * genuinely external destination.
 *
 * Tiles can be stored as relative routes ("/free"), bare paths ("bitbot"),
 * or full URLs ("https://bitpopart.com/bitbot/"). Anything that stays on
 * this site — relative paths and absolute URLs on the site's own host —
 * renders as an in-app `<Link>` so it opens in the same frame, never a new
 * tab. Only links to OTHER hosts (and non-http schemes) open externally.
 */
// The site's canonical hosts (CNAME → bitpopart.com). Full URLs pointing at
// these open in-app even when the visitor is on a mirror/preview origin.
const SITE_HOSTS = new Set(['bitpopart.com', 'www.bitpopart.com']);

function internalPathFor(linkUrl: string): string | null {
  const trimmed = (linkUrl || '').trim();
  if (!trimmed) return null;
  // Protocol-relative ("//host/...") is a different host — external.
  if (trimmed.startsWith('//')) return null;
  // No scheme → treat as an in-app route (pad with a leading "/" so the
  // router resolves it from the root, keeping any query/hash intact).
  if (!/^[a-z][a-z0-9+.-]*:/i.test(trimmed)) {
    return trimmed.startsWith('/') ? trimmed : '/' + trimmed;
  }
  // Only http(s) can be same-site; mailto:, tel:, data:, etc. stay external.
  if (!/^https?:\/\//i.test(trimmed)) return null;
  try {
    const u = new URL(trimmed);
    const host = u.hostname.toLowerCase();
    const sameSite = SITE_HOSTS.has(host) || host === window.location.hostname.toLowerCase();
    if (!sameSite) return null;
    // Strip the origin — the in-app router handles the path (and the
    // trailing slash, which v6 matches loosely).
    const path = u.pathname === '' ? '/' : u.pathname;
    return path + u.search + u.hash;
  } catch {
    return null; // Unparseable URL — keep it as an external link.
  }
}

function PhotoGrid({ tiles }: { tiles: GridTile[] }) {
  if (tiles.length === 0) {
    return (
      <div className="flex flex-col items-center justify-center py-24 gap-4 text-muted-foreground">
        <LayoutGrid className="h-12 w-12 opacity-20" />
        <p className="text-sm">No tiles configured yet. Add some in Homepage Settings → Grid Tiles (they appear at the top of the homepage).</p>
      </div>
    );
  }

  const sorted = [...tiles].sort((a, b) => a.order - b.order);

  return (
    <div className="grid grid-cols-3 sm:grid-cols-4 md:grid-cols-5 lg:grid-cols-6 gap-1 sm:gap-1.5">
      {sorted.map((tile, index) => {
        const internalPath = internalPathFor(tile.linkUrl);
        // The first rows are on screen at once: load them right away
        const inner = <PhotoGridTile tile={tile} priority={index < 12} />;

        return internalPath === null ? (
          <a key={tile.id} href={tile.linkUrl} target="_blank" rel="noopener noreferrer" className="block rounded-sm overflow-hidden focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-purple-500">
            {inner}
          </a>
        ) : (
          <Link key={tile.id} to={internalPath} className="block rounded-sm overflow-hidden focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-purple-500">
            {inner}
          </Link>
        );
      })}
    </div>
  );
}

function ThumbnailSkeleton() {
  return (
    <Card className="bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm">
      {/* Potential image area */}
      <div className="aspect-video">
        <Skeleton className="w-full h-full" />
      </div>
      <CardHeader className="pb-3">
        <div className="flex items-center space-x-3">
          <Skeleton className="h-10 w-10 rounded-full" />
          <div className="space-y-1">
            <Skeleton className="h-4 w-24" />
            <Skeleton className="h-3 w-20" />
          </div>
        </div>
      </CardHeader>
      <CardContent className="pt-0">
        <div className="space-y-2">
          <Skeleton className="h-3 w-full" />
          <Skeleton className="h-3 w-4/5" />
          <Skeleton className="h-3 w-3/5" />
        </div>
      </CardContent>
    </Card>
  );
}

/**
 * Skeleton shown while homepage settings load. Until settings arrive we don't
 * know which sections are enabled, so the gallery would otherwise render as a
 * blank page that suddenly pops in. This reserves the layout with a couple of
 * section placeholders so the cold start shows a loading state instead.
 */
function HomepageSectionsSkeleton() {
  return (
    <div className="space-y-16">
      {[0, 1].map((section) => (
        <div key={section} className="mb-16">
          <div className="mb-8 space-y-2">
            <Skeleton className="h-8 w-64" />
            <Skeleton className="h-4 w-96 max-w-full" />
          </div>
          <div className="grid md:grid-cols-3 gap-6">
            {[0, 1, 2].map((i) => (
              <ThumbnailSkeleton key={i} />
            ))}
          </div>
        </div>
      ))}
    </div>
  );
}



/** Legacy homepage sections that are currently switched off. */
const LEGACY_HOME_SECTIONS_ENABLED: boolean = false;

const Index = () => {
  const { getGradientStyle: _getGradientStyle } = useThemeColors();
  const { data: homepageSettings, isLoading: settingsLoading } = useHomepageSettings();
  const author = useAuthor(ADMIN_HEX);
  const metadata: NostrMetadata | undefined = author.data?.metadata;
  
  // View mode — default to 'grid', override once from relay settings on first load
  const [viewMode, setViewMode] = useState<HomepageView>('grid');
  const viewModeSet = useRef(false);
  useEffect(() => {
    if (!viewModeSet.current && homepageSettings?.defaultView) {
      setViewMode(homepageSettings.defaultView);
      viewModeSet.current = true;
    } else if (!viewModeSet.current && homepageSettings) {
      viewModeSet.current = true;
    }
  }, [homepageSettings]);

  // Extract sections and buttons from the new settings shape
  const sections = homepageSettings?.sections;
  const allButtons = homepageSettings?.buttons || [];
  const gridTiles = homepageSettings?.gridTiles || [];

  // Get ordered section IDs based on settings
  const orderedSections = sections?.filter(s => s.enabled).map(s => s.id) || [];

  // Whether settings have resolved enough to render the real view. While false
  // (cold start, no cache) we show HomepageSectionsSkeleton instead of a blank
  // page that suddenly pops in.
  const settingsReady = !settingsLoading || !!homepageSettings;
  
  // Hero buttons (top of page) sorted by order
  const _heroButtons = allButtons.filter(b => b.isHero).sort((a, b) => a.order - b.order);
  
  // Inter-section buttons (after a specific section)
  const getInterButtons = (sectionId: string) =>
    allButtons.filter(b => !b.isHero && b.afterSectionId === sectionId).sort((a, b) => a.order - b.order);

  // Helper to check if section is enabled
  const isSectionEnabled = (id: string) => {
    // If settings haven't loaded yet, show only essential sections (not nostr-projects)
    if (!sections) return ['projects', 'art', 'cards', 'free-downloads', 'news'].includes(id);
    // Otherwise only show if in enabled list
    return orderedSections.includes(id);
  };

  const galleryActive = settingsReady && viewMode === 'gallery';
  const progressActive = settingsReady && viewMode === 'progress';

  const { data: adminNotes, isLoading: notesLoading, error: notesError } = useLatestAdminNotes(3, { enabled: galleryActive });
  const { data: latestCards, isLoading: cardsLoading, error: cardsError } = useLatestCards(3, { enabled: galleryActive });
  // Shop products for homepage section (up to 6 featured)
  const { data: allShopProducts, isLoading: shopProductsLoading } = useMarketplaceProducts(undefined);
  const { data: featuredArtworks, isLoading: artworksLoading, isFetching: artworksFetching, error: artworksError } = useArtworks('all', { enabled: galleryActive });
  const { data: featuredProjects } = useFeaturedProjects({ enabled: galleryActive });
  // Consider artworks still loading if there's no data yet (first load OR background refetch with empty cache)
  const artworksStillLoading = artworksLoading || (artworksFetching && !featuredArtworks);
  
  // Get all #bitpopart posts (used by progress view and gallery)
  const { data: _allArtProgressPosts, isLoading: allArtProgressLoading } = useBitPopArtPosts({ enabled: galleryActive || progressActive });
  // Get selected posts (manually selected in admin)
  const { data: selectedArtProgressPosts } = useFeaturedBitPopArtPosts({ enabled: galleryActive || progressActive });
  
  // Show only selected posts (those checked in admin panel)
  const artProgressPosts = selectedArtProgressPosts || [];
  const artProgressLoading = allArtProgressLoading;
  
  // Free Downloads — latest wallpaper, gif, animation
  const { data: wallpapers = [] } = useAppMedia('app-wallpaper', { enabled: galleryActive });
  const { data: gifs = [] } = useAppMedia('app-gif', { enabled: galleryActive });
  const { data: animations = [] } = useAnimations({ enabled: galleryActive });

  // Placeholder data for features not yet implemented
  interface FeaturedNostrProjectItem {
    id: string;
    title: string;
    description: string;
    images: string[];
    price_sats: number;
    badge_naddr?: string;
    badge_image?: string;
  }
  interface FeaturedPageItem {
    id: string;
    title: string;
    header_image?: string;
  }
  const featuredNostrProjects: FeaturedNostrProjectItem[] = [];
  const customPages: FeaturedPageItem[] = [];

  const _displayName = metadata?.name ?? genUserName(ADMIN_HEX);

  // Get first 3 artworks for featured section
  const featuredArtworksList = featuredArtworks?.slice(0, 3) || [];
  // Get first 3 featured Nostr projects
  const featuredNostrProjectsList = featuredNostrProjects?.slice(0, 3) || [];
  // Get first 3 custom pages
  const featuredPagesList = customPages?.slice(0, 3) || [];
  // Get first 6 shop products for homepage
  const featuredShopProducts = allShopProducts?.slice(0, 6) || [];

  // Get section settings
  const getSectionSettings = (id: string) => {
    return sections?.find(s => s.id === id) || null;
  };

  console.log('[Homepage] Ordered sections:', orderedSections);

  // Section renderer map
  const renderSection = (sectionId: string) => {
    const settings = getSectionSettings(sectionId);
    
    switch (sectionId) {
      case 'nostr-projects':
        return renderNostrProjectsSection(settings);
      case 'projects':
        return renderProjectsSection(settings);
      case 'art':
        return renderArtSection(settings);
      case 'cards':
        return renderCardsSection(settings);
      case 'free-downloads':
        return renderFreeDownloadsSection(settings);
      case 'shop':
        return renderShopSection(settings);
      case 'pages':
        return renderPagesSection(settings);
      case 'news':
        return renderNewsSection(settings);
      default:
        return null;
    }
  };

  const renderNostrProjectsSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="nostr-projects" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Nostr Projects'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Join collaborative art - Select an image & pay in sats'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/nostr-projects" className="flex items-center space-x-2">
              <Users className="h-4 w-4" />
              <span>View All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {featuredNostrProjectsList.length > 0 ? (
          <div className="grid md:grid-cols-3 gap-6">
            {featuredNostrProjectsList.map((project, index) => (
              <Card
                key={project.id}
                className="group overflow-hidden cursor-pointer hover:shadow-2xl transition-all duration-300 bg-white dark:bg-gray-800 animate-in fade-in slide-in-from-bottom-4"
                style={{ animationDelay: `${index * 100}ms` }}
                onClick={() => window.location.href = `/nostr-projects/${project.id}`}
              >
                <div className="relative h-56 overflow-hidden bg-gradient-to-br from-purple-100 to-pink-100 dark:from-purple-900/20 dark:to-pink-900/20">
                  <div className="grid grid-cols-2 gap-1 h-full p-2">
                    {project.images.slice(0, 4).map((img, imgIndex) => (
                      <div key={imgIndex} className="relative overflow-hidden rounded-lg">
                        <img
                          src={img}
                          alt=""
                          className="w-full h-full object-cover group-hover:scale-110 transition-transform duration-500"
                        />
                      </div>
                    ))}
                  </div>
                  
                  {/* Badge Thumbnail */}
                  {project.badge_naddr && project.badge_image && (
                    <a
                      href={`https://badges.page/a/${project.badge_naddr}`}
                      target="_blank"
                      rel="noopener noreferrer"
                      className="absolute top-2 right-2 z-10"
                      onClick={(e) => e.stopPropagation()}
                    >
                      <div className="relative group/badge">
                        <img
                          src={project.badge_image}
                          alt="Project badge"
                          className="w-16 h-16 rounded-full border-4 border-white dark:border-gray-800 shadow-lg hover:scale-110 transition-transform duration-200"
                        />
                        <div className="absolute inset-0 rounded-full bg-black/60 opacity-0 group-hover/badge:opacity-100 transition-opacity duration-200 flex items-center justify-center">
                          <Award className="h-6 w-6 text-white" />
                        </div>
                      </div>
                    </a>
                  )}
                  
                  <div className="absolute inset-0 bg-gradient-to-t from-black/60 via-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                </div>

                <CardHeader>
                  <CardTitle className="text-xl group-hover:text-purple-600 transition-colors flex items-center justify-between">
                    <span className="truncate">{project.title}</span>
                    <Badge variant="default" className="gap-1 shrink-0">
                      <Zap className="h-3 w-3" />
                      {project.price_sats.toLocaleString()}
                    </Badge>
                  </CardTitle>
                  <CardDescription className="line-clamp-2">
                    {project.description}
                  </CardDescription>
                  <div className="flex items-center gap-2 pt-2">
                    <Badge variant="outline" className="gap-1 text-xs">
                      <Sparkles className="h-3 w-3" />
                      {project.images.length} images
                    </Badge>
                  </div>
                </CardHeader>
              </Card>
            ))}
          </div>
        ) : (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <Users className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Nostr Projects</CardTitle>
                  <CardDescription>No projects available yet.</CardDescription>
                </div>
              </div>
            </CardContent>
          </Card>
        )}
      </div>
    );
  };

  const renderProjectsSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="projects" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Projects'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'By BitPopArt'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/projects" className="flex items-center space-x-2">
              <FolderKanban className="h-4 w-4" />
              <span>View All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {featuredProjects && featuredProjects.length > 0 ? (
          <div className="grid md:grid-cols-3 gap-6">
            {featuredProjects.map((project, index) => {
            const handleClick = () => {
              if (project.url) {
                if (project.url.startsWith('http')) {
                  window.open(project.url, '_blank');
                } else {
                  window.location.href = project.url;
                }
              }
            };

            return (
              <Card
                key={project.id}
                className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden animate-in fade-in slide-in-from-bottom-4"
                style={{ animationDelay: `${index * 100}ms` }}
                onClick={handleClick}
              >
                {(() => {
                  const thumb = project.thumbnail ?? '';
                  const gradient = ('gradient' in project ? project.gradient : '') as string;
                  const emoji = ('emoji' in project ? project.emoji : '') as string;
                  const isSvg = thumb.endsWith('.svg');

                  if (thumb && isSvg && gradient) {
                    // SVG icon on coloured gradient background
                    return (
                      <div className={`aspect-square relative overflow-hidden bg-gradient-to-br ${gradient} flex items-center justify-center`}>
                        <img
                          src={thumb}
                          alt={project.name}
                          className="h-20 w-20 object-contain drop-shadow-lg group-hover:scale-110 transition-transform duration-300"
                        />
                        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                      </div>
                    );
                  } else if (thumb) {
                    return (
                      <div className="aspect-square relative overflow-hidden">
                        <img
                          src={thumb}
                          alt={project.name}
                          className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
                        />
                        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                      </div>
                    );
                  } else {
                    return (
                      <div className={`aspect-square relative overflow-hidden bg-gradient-to-br ${gradient || 'from-orange-100 via-pink-100 to-yellow-100 dark:from-orange-900/20 dark:via-pink-900/20 dark:to-yellow-900/20'} flex items-center justify-center`}>
                        {emoji ? (
                          <span className="text-5xl opacity-90">{emoji}</span>
                        ) : (
                          <FolderKanban className="h-12 w-12 text-orange-400 dark:text-orange-500" />
                        )}
                      </div>
                    );
                  }
                })()}

                <CardHeader className="pb-3">
                  <div className="flex items-center space-x-2">
                    <FolderKanban className="h-4 w-4 text-orange-600" />
                    <CardTitle className="text-sm font-semibold truncate">
                      {project.name}
                    </CardTitle>
                  </div>
                  <div className="flex items-center space-x-1 text-xs text-muted-foreground">
                    <span>by BitPopArt</span>
                  </div>
                </CardHeader>
                <CardContent className="pt-0">
                  <div className="text-sm text-gray-600 dark:text-gray-300 mb-3 line-clamp-2">
                    {project.description.substring(0, 80)}...
                  </div>
                  <div className="flex items-center text-orange-600 group-hover:text-orange-700 transition-colors">
                    <span className="text-xs font-medium">View project</span>
                    <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
                  </div>
                </CardContent>
              </Card>
            );
          })}
          </div>
        ) : (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <FolderKanban className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Projects</CardTitle>
                  <CardDescription>No projects available yet.</CardDescription>
                </div>
              </div>
            </CardContent>
          </Card>
        )}
      </div>
    );
  };

  const renderArtSection = (settings: ReturnType<typeof getSectionSettings>) => {
    // Always render section
    
    return (
      <div key="art" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Art'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Browse artwork gallery'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/art" className="flex items-center space-x-2">
              <Palette className="h-4 w-4" />
              <span>Browse Gallery</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {artworksError && (
          <Card className="border-dashed border-orange-200 dark:border-orange-800 bg-orange-50/50 dark:bg-orange-900/10">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <Palette className="h-8 w-8 mx-auto text-orange-500" />
                <div>
                  <CardTitle className="text-orange-600 dark:text-orange-400 mb-2 text-lg">
                    Unable to Load Artworks
                  </CardTitle>
                  <CardDescription>
                    Try switching to a different relay to discover artworks.
                  </CardDescription>
                </div>
                <RelaySelector className="w-full" />
              </div>
            </CardContent>
          </Card>
        )}

        {artworksStillLoading && (
          <div className="grid md:grid-cols-3 gap-6">
            {Array.from({ length: 3 }).map((_, i) => (
              <ThumbnailSkeleton key={i} />
            ))}
          </div>
        )}

        {/* Only show "No Artworks Found" when we have definitely finished loading AND got nothing back */}
        {featuredArtworksList.length === 0 && !artworksStillLoading && !artworksError && (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <Palette className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Artworks Found</CardTitle>
                  <CardDescription>
                    No artworks found yet. Try switching to a different relay or explore the art gallery!
                  </CardDescription>
                </div>
                <div className="flex flex-col sm:flex-row gap-2">
                  <RelaySelector className="flex-1" />
                  <Button size="sm" asChild>
                    <Link to="/art">Browse Gallery</Link>
                  </Button>
                </div>
              </div>
            </CardContent>
          </Card>
        )}

        {featuredArtworksList.length > 0 && (
          <div className="grid md:grid-cols-3 gap-6">
            {featuredArtworksList.map((artwork, index) => (
              <Link
                key={artwork.id}
                to={`/art/${artwork.id}`}
                className="block animate-in fade-in slide-in-from-bottom-4"
                style={{ animationDelay: `${index * 100}ms` }}
              >
                <ArtworkThumbnail artwork={artwork} />
              </Link>
            ))}
          </div>
        )}
      </div>
    );
  };

  const renderCardsSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="cards" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Cards'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Send a positive vibe to someone'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/cards" className="flex items-center space-x-2">
              <CreditCard className="h-4 w-4" />
              <span>Browse All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {cardsError && (
          <Card className="border-dashed border-blue-200 dark:border-blue-800 bg-blue-50/50 dark:bg-blue-900/10">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <CreditCard className="h-8 w-8 mx-auto text-blue-500" />
                <div>
                  <CardTitle className="text-blue-600 dark:text-blue-400 mb-2 text-lg">
                    Unable to Load Cards
                  </CardTitle>
                  <CardDescription>
                    Try switching to a different relay to discover cards.
                  </CardDescription>
                </div>
                <RelaySelector className="w-full" />
              </div>
            </CardContent>
          </Card>
        )}

        {cardsLoading && (
          <div className="grid md:grid-cols-3 gap-6">
            {Array.from({ length: 3 }).map((_, i) => (
              <ThumbnailSkeleton key={i} />
            ))}
          </div>
        )}

        {latestCards && latestCards.length === 0 && (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <CreditCard className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Cards Found</CardTitle>
                  <CardDescription>
                    No cards found yet. Try switching to a different relay or create the first card!
                  </CardDescription>
                </div>
                <div className="flex flex-col sm:flex-row gap-2">
                  <RelaySelector className="flex-1" />
                  <Button size="sm" asChild>
                    <Link to="/cards">Send Card</Link>
                  </Button>
                </div>
              </div>
            </CardContent>
          </Card>
        )}

        {latestCards && latestCards.length > 0 && (
          <div className="grid md:grid-cols-3 gap-6">
            {latestCards.map((card, index) => {
              const naddr = nip19.naddrEncode({
                identifier: card.id,
                pubkey: card.event.pubkey,
                kind: card.event.kind,
              });

              return (
                <Link
                  key={card.id}
                  to={`/card/${naddr}`}
                  className="block animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 100}ms` }}
                >
                  <CardThumbnail card={card} />
                </Link>
              );
            })}
          </div>
        )}
      </div>
    );
  };

  const renderFreeDownloadsSection = (settings: ReturnType<typeof getSectionSettings>) => {
    // Pick the most-recently uploaded item from each category
    const latestWallpaper = wallpapers[0] ?? null;
    const latestGif = gifs[0] ?? null;
    const latestAnimation = animations[0] ?? null;

    const isLoading = !wallpapers.length && !gifs.length && !animations.length;

    const items = [
      {
        key: 'wallpaper',
        label: 'Wallpaper',
        to: '/wallpapers',
        btnLabel: 'All Wallpapers',
        icon: <ImageIcon className="h-8 w-8 text-teal-400" />,
        accentFrom: 'from-teal-500',
        accentTo: 'to-cyan-500',
        borderColor: 'border-teal-200 dark:border-teal-800',
        bgColor: 'from-teal-100 to-cyan-100 dark:from-teal-900/30 dark:to-cyan-900/30',
        badgeBg: 'bg-teal-600/90',
        item: latestWallpaper,
        thumb: latestWallpaper?.image_url ?? null,
        title: latestWallpaper?.title ?? null,
        isVideo: false,
      },
      {
        key: 'gif',
        label: 'GIF',
        to: '/gifs',
        btnLabel: 'All GIFs',
        icon: <Clapperboard className="h-8 w-8 text-amber-400" />,
        accentFrom: 'from-amber-500',
        accentTo: 'to-orange-500',
        borderColor: 'border-amber-200 dark:border-amber-800',
        bgColor: 'from-amber-100 to-orange-100 dark:from-amber-900/30 dark:to-orange-900/30',
        badgeBg: 'bg-amber-600/90',
        item: latestGif,
        thumb: latestGif?.image_url ?? null,
        title: latestGif?.title ?? null,
        isVideo: false,
      },
      {
        key: 'animation',
        label: 'Animation',
        to: '/animations',
        btnLabel: 'All Animations',
        icon: <Play className="h-8 w-8 text-violet-400" />,
        accentFrom: 'from-violet-500',
        accentTo: 'to-purple-500',
        borderColor: 'border-violet-200 dark:border-violet-800',
        bgColor: 'from-violet-100 to-purple-100 dark:from-violet-900/30 dark:to-purple-900/30',
        badgeBg: 'bg-violet-600/90',
        item: latestAnimation,
        thumb: latestAnimation?.thumb_url ?? null,
        title: latestAnimation?.title ?? null,
        isVideo: true,
      },
    ];

    return (
      <div key="free-downloads" className="mb-16">
        {/* Header */}
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Free Downloads'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Wallpapers, GIFs & Animations — all free to download'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/wallpapers" className="flex items-center space-x-2">
              <Download className="h-4 w-4" />
              <span>Browse All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {/* Three-column grid */}
        {isLoading ? (
          <div className="grid md:grid-cols-3 gap-6">
            {[0, 1, 2].map(i => (
              <Card key={i} className="overflow-hidden">
                <Skeleton className="aspect-video w-full" />
                <div className="p-4 space-y-2">
                  <Skeleton className="h-4 w-3/4" />
                  <Skeleton className="h-8 w-full" />
                </div>
              </Card>
            ))}
          </div>
        ) : (
          <div className="grid md:grid-cols-3 gap-6">
            {items.map((col, index) => (
              <div
                key={col.key}
                className="animate-in fade-in slide-in-from-bottom-4 flex flex-col"
                style={{ animationDelay: `${index * 100}ms` }}
              >
                <Card className={`overflow-hidden border ${col.borderColor} bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group flex-1 flex flex-col`}>
                  {/* Thumbnail */}
                  <div className="aspect-video relative overflow-hidden">
                    {col.thumb ? (
                      <>
                        <img
                          src={col.thumb}
                          alt={col.title ?? col.label}
                          className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-500"
                          loading="lazy"
                        />
                        {/* Play overlay for animations */}
                        {col.isVideo && (
                          <div className="absolute inset-0 flex items-center justify-center bg-black/20 group-hover:bg-black/35 transition-colors">
                            <div className="w-12 h-12 rounded-full bg-white/90 group-hover:bg-white flex items-center justify-center shadow-lg transform group-hover:scale-110 transition-all duration-300">
                              <Play className="w-5 h-5 text-gray-900 ml-0.5" fill="currentColor" />
                            </div>
                          </div>
                        )}
                        {/* Category badge top-left */}
                        <span className={`absolute top-2 left-2 ${col.badgeBg} text-white text-[10px] font-bold px-2 py-0.5 rounded-md`}>
                          {col.label}
                        </span>
                        {/* Gradient hover overlay */}
                        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                      </>
                    ) : (
                      <div className={`w-full h-full bg-gradient-to-br ${col.bgColor} flex items-center justify-center`}>
                        {col.icon}
                        <span className="absolute bottom-2 left-0 right-0 text-center text-xs text-muted-foreground">Coming soon</span>
                      </div>
                    )}
                  </div>

                  {/* Info */}
                  <div className="p-4 flex flex-col gap-3 flex-1">
                    {col.title && (
                      <p className="text-sm font-semibold line-clamp-2 leading-tight group-hover:text-amber-600 dark:group-hover:text-amber-400 transition-colors">
                        {col.title}
                      </p>
                    )}

                    {/* CTA button */}
                    <Button
                      asChild
                      size="sm"
                      className={`w-full mt-auto gap-2 text-white border-0 bg-gradient-to-r ${col.accentFrom} ${col.accentTo} hover:opacity-90`}
                    >
                      <Link to={col.to}>
                        <Download className="h-3.5 w-3.5" />
                        {col.btnLabel}
                      </Link>
                    </Button>
                  </div>
                </Card>
              </div>
            ))}
          </div>
        )}
      </div>
    );
  };

  const renderShopSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="shop" className="mb-16">
        {/* Header */}
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Shop'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Buy exclusive Bitcoin pop art — pay with Lightning ⚡'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/shop" className="flex items-center space-x-2">
              <ShoppingCart className="h-4 w-4" />
              <span>View All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {/* Products grid */}
        {shopProductsLoading && (
          <div className="grid grid-cols-2 md:grid-cols-3 lg:grid-cols-6 gap-4">
            {Array.from({ length: 6 }).map((_, i) => (
              <div key={i} className="space-y-2">
                <Skeleton className="aspect-square w-full rounded-lg" />
                <Skeleton className="h-3 w-3/4" />
                <Skeleton className="h-3 w-1/2" />
              </div>
            ))}
          </div>
        )}

        {!shopProductsLoading && featuredShopProducts.length === 0 && (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <ShoppingCart className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Products Yet</CardTitle>
                  <CardDescription>
                    Check back soon for new products, or visit the shop directly.
                  </CardDescription>
                </div>
                <Button size="sm" asChild>
                  <Link to="/shop">Visit Shop</Link>
                </Button>
              </div>
            </CardContent>
          </Card>
        )}

        {featuredShopProducts.length > 0 && (
          <>
            <div className="grid grid-cols-2 md:grid-cols-3 lg:grid-cols-6 gap-4">
              {featuredShopProducts.map((product, index) => (
                <Link
                  key={product.id}
                  to={product.type === 'physical' ? `/shop/${product.id}` : `/shop`}
                  className="block animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 80}ms` }}
                >
                  <ShopProductThumbnail product={product} />
                </Link>
              ))}
            </div>
            {(allShopProducts?.length ?? 0) > 6 && (
              <div className="mt-6 text-center">
                <Button variant="outline" asChild>
                  <Link to="/shop" className="gap-2">
                    <ShoppingCart className="h-4 w-4" />
                    View all {allShopProducts!.length} products
                  </Link>
                </Button>
              </div>
            )}
          </>
        )}
      </div>
    );
  };

  const renderPagesSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="pages" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Pages'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'Explore custom content'}
            </p>
          </div>
        </div>

        {featuredPagesList.length > 0 ? (
          <div className="grid md:grid-cols-3 gap-6">
            {featuredPagesList.map((page, index) => (
            <Link
              key={page.id}
              to={`/${page.id}`}
              className="block animate-in fade-in slide-in-from-bottom-4"
              style={{ animationDelay: `${index * 100}ms` }}
            >
              <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden">
                {page.header_image && (
                  <div className="aspect-video relative overflow-hidden">
                    <img
                      src={page.header_image}
                      alt={page.title}
                      className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
                      onError={(e) => {
                        const container = e.currentTarget.parentElement;
                        if (container) {
                          container.style.display = 'none';
                        }
                      }}
                    />
                    <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                  </div>
                )}
                <CardHeader className="pb-3">
                  <div className="flex items-center space-x-2">
                    <FileText className="h-4 w-4 text-teal-600" />
                    <CardTitle className="text-sm font-semibold truncate">
                      {page.title}
                    </CardTitle>
                  </div>
                </CardHeader>
                <CardContent className="pt-0">
                  <div className="flex items-center text-teal-600 group-hover:text-teal-700 transition-colors">
                    <span className="text-xs font-medium">View page</span>
                    <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
                  </div>
                </CardContent>
              </Card>
            </Link>
          ))}
          </div>
        ) : (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <FileText className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Pages</CardTitle>
                  <CardDescription>No custom pages available yet.</CardDescription>
                </div>
              </div>
            </CardContent>
          </Card>
        )}
      </div>
    );
  };

  const renderNewsSection = (settings: ReturnType<typeof getSectionSettings>) => {
    return (
      <div key="news" className="mb-16">
        <div className="flex items-center justify-between mb-8">
          <div>
            <h2 className="text-3xl font-bold mb-2">{settings?.title || 'Nostr News'}</h2>
            <p className="text-gray-600 dark:text-gray-300">
              {settings?.subtitle || 'From BitPopArt'}
            </p>
          </div>
          <Button variant="outline" asChild>
            <Link to="/feed" className="flex items-center space-x-2">
              <Rss className="h-4 w-4" />
              <span>View All</span>
              <ArrowRight className="h-4 w-4" />
            </Link>
          </Button>
        </div>

        {notesError && (
          <Card className="border-dashed border-orange-200 dark:border-orange-800 bg-orange-50/50 dark:bg-orange-900/10">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <MessageSquare className="h-8 w-8 mx-auto text-orange-500" />
                <div>
                  <CardTitle className="text-orange-600 dark:text-orange-400 mb-2 text-lg">
                    Unable to Load Updates
                  </CardTitle>
                  <CardDescription>
                    Try switching to a different relay to see the latest updates.
                  </CardDescription>
                </div>
                <RelaySelector className="w-full" />
              </div>
            </CardContent>
          </Card>
        )}

        {notesLoading && (
          <div className="grid md:grid-cols-3 gap-6">
            {Array.from({ length: 3 }).map((_, i) => (
              <ThumbnailSkeleton key={i} />
            ))}
          </div>
        )}

        {adminNotes && adminNotes.length === 0 && (
          <Card className="border-dashed">
            <CardContent className="py-8 px-6 text-center">
              <div className="max-w-sm mx-auto space-y-4">
                <MessageSquare className="h-8 w-8 mx-auto text-gray-400" />
                <div>
                  <CardTitle className="mb-2">No Updates Found</CardTitle>
                  <CardDescription>
                    No recent updates found. Try switching to a different relay.
                  </CardDescription>
                </div>
                <RelaySelector className="w-full" />
              </div>
            </CardContent>
          </Card>
        )}

        {adminNotes && adminNotes.length > 0 && (
          <div className="grid md:grid-cols-3 gap-6">
            {adminNotes.map((note, index) => (
              <Link
                key={note.id}
                to="/feed"
                className="block animate-in fade-in slide-in-from-bottom-4"
                style={{ animationDelay: `${index * 100}ms` }}
              >
                <NoteThumbnail event={note} />
              </Link>
            ))}
          </div>
        )}
      </div>
    );
  };

  useSeoMeta({
    title: 'BitPopArt - Love, Freedom & Joy Pop Art',
    description: 'Create Good Vibes POP cards, collect exclusive badges, join collaborative art projects, and discover Bitcoin-inspired pop art on Nostr. By world traveler & artist Johannes Oppewal.',
    keywords: 'bitcoin art, pop art, nostr, satoshi, digital art, good vibes, love, freedom, joy, happiness, artist, johannes oppewal, world traveler, digital cards, badges, bitcoin lightning, bitcoin community',
    author: 'Johannes Oppewal (BitPopArt)',
    ogType: 'website',
    ogTitle: 'BitPopArt - Love, Freedom & Joy Pop Art',
    ogDescription: 'Create Good Vibes POP cards, collect exclusive badges, join collaborative art projects, and discover Bitcoin-inspired pop art on Nostr.',
    ogImage: 'https://bitpopart.com/bitpopart-logo.png',
    ogImageWidth: '1200',
    ogImageHeight: '1200',
    ogImageAlt: 'BitPopArt - Love, Freedom & Joy Pop Art',
    ogSiteName: 'BitPopArt',
    ogUrl: 'https://bitpopart.com/',
    twitterCard: 'summary_large_image',
    twitterTitle: 'BitPopArt - Love, Freedom & Joy Pop Art',
    twitterDescription: 'Create Good Vibes POP cards, collect exclusive badges, join collaborative art projects, and discover Bitcoin-inspired pop art on Nostr.',
    twitterImage: 'https://bitpopart.com/bitpopart-logo.png',
    twitterImageAlt: 'BitPopArt logo',
    robots: 'index, follow, max-snippet:-1, max-image-preview:large, max-video-preview:-1',
  });

  return (
    <div className="min-h-screen bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20">
      <div className="container mx-auto px-4 py-8">
      <h1 className="sr-only">BitPopArt: Bitcoin pop art, Just B collectibles and good vibes cards on Nostr</h1>


        {/* Love PopArt Banner — compact inline category icon nav */}
        <div className="mb-5">
          <div className="relative rounded-xl bg-gradient-to-r from-pink-500 via-rose-500 to-orange-500 p-[2px] shadow-md">
            <div className="relative rounded-xl bg-gradient-to-r from-pink-50 via-rose-50 to-orange-50 dark:from-pink-950/80 dark:via-rose-950/80 dark:to-orange-950/80 px-4 py-3">
              {/* Decorative background */}
              <div className="absolute inset-0 pointer-events-none select-none overflow-hidden opacity-10 rounded-xl">
                <span className="absolute top-0 right-10 text-4xl">❤️</span>
                <span className="absolute bottom-0 right-32 text-3xl">🎨</span>
              </div>

              {/* Scroll container with right-fade hint on mobile */}
              <div className="relative">
                {/* Fade-out on right edge — only visible on mobile when content overflows */}
                <div className="pointer-events-none absolute right-0 top-0 bottom-0 w-8 bg-gradient-to-l from-pink-50 dark:from-pink-950 to-transparent z-20 sm:hidden" />

                {/* Single compact row: view switcher + icons */}
                <div className="relative z-10 flex flex-nowrap items-center gap-x-3 overflow-x-auto pb-1 sm:flex-wrap sm:justify-center sm:overflow-visible sm:pb-0 scrollbar-none" style={{ scrollbarWidth: 'none', msOverflowStyle: 'none' }}>
                {/* View mode switcher: Gallery / Photo Grid / Art Progress */}
                <div className="flex items-center gap-1">
                  <button
                    onClick={() => setViewMode('gallery')}
                    title="Gallery"
                    className={`flex flex-col items-center gap-0.5 group transition-all duration-200 ${viewMode === 'gallery' ? 'opacity-100' : 'opacity-60 hover:opacity-90'}`}
                  >
                    <div className={`w-9 h-9 rounded-lg flex items-center justify-center transition-all duration-200 group-hover:scale-110 ${viewMode === 'gallery' ? 'bg-gradient-to-br from-orange-500 to-pink-500 shadow-md' : 'bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm'}`}>
                      <Palette className={`h-4 w-4 ${viewMode === 'gallery' ? 'text-white' : 'text-orange-500'}`} />
                    </div>
                    <span className={`text-[9px] font-bold leading-tight ${viewMode === 'gallery' ? 'text-orange-600 dark:text-orange-400' : 'text-gray-500 dark:text-gray-400'}`}>Gallery</span>
                  </button>
                  <button
                    onClick={() => setViewMode('grid')}
                    title="Photo Grid"
                    className={`flex flex-col items-center gap-0.5 group transition-all duration-200 ${viewMode === 'grid' ? 'opacity-100' : 'opacity-60 hover:opacity-90'}`}
                  >
                    <div className={`w-9 h-9 rounded-lg flex items-center justify-center transition-all duration-200 group-hover:scale-110 ${viewMode === 'grid' ? 'bg-gradient-to-br from-purple-500 to-pink-500 shadow-md' : 'bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm'}`}>
                      <LayoutGrid className={`h-4 w-4 ${viewMode === 'grid' ? 'text-white' : 'text-purple-500'}`} />
                    </div>
                    <span className={`text-[9px] font-bold leading-tight ${viewMode === 'grid' ? 'text-purple-600 dark:text-purple-400' : 'text-gray-500 dark:text-gray-400'}`}>Photo Grid</span>
                  </button>
                  <button
                    onClick={() => setViewMode('progress')}
                    title="Art Progress"
                    className={`flex flex-col items-center gap-0.5 group transition-all duration-200 ${viewMode === 'progress' ? 'opacity-100' : 'opacity-60 hover:opacity-90'}`}
                  >
                    <div className={`w-9 h-9 rounded-lg flex items-center justify-center transition-all duration-200 group-hover:scale-110 ${viewMode === 'progress' ? 'bg-gradient-to-br from-indigo-500 to-purple-500 shadow-md' : 'bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm'}`}>
                      <Pencil className={`h-4 w-4 ${viewMode === 'progress' ? 'text-white' : 'text-indigo-500'}`} />
                    </div>
                    <span className={`text-[9px] font-bold leading-tight ${viewMode === 'progress' ? 'text-indigo-600 dark:text-indigo-400' : 'text-gray-500 dark:text-gray-400'}`}>Art Progress</span>
                  </button>
                </div>

                {/* Divider */}
                <div className="h-6 w-px bg-rose-300/60 dark:bg-rose-600/40 flex-shrink-0" />

                {/* Art — highlighted */}
                <Link to="/art" title="Art" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-fuchsia-500 to-purple-600 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Palette className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-fuchsia-600 dark:text-fuchsia-400 leading-tight">Art</span>
                </Link>

                {/* Shop — highlighted */}
                <Link to="/shop" title="Shop" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-pink-500 to-rose-500 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <ShoppingCart className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-rose-600 dark:text-rose-400 leading-tight">Shop</span>
                </Link>

                {/* Images */}
                <Link to="/free" title="Images" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <ImageIcon className="h-4 w-4 text-pink-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Images</span>
                </Link>

                {/* Wallpapers */}
                <Link to="/wallpapers" title="Wallpapers" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <LayoutGrid className="h-4 w-4 text-violet-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Wallpapers</span>
                </Link>

                {/* Memes */}
                <Link to="/memes" title="Memes" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Wand2 className="h-4 w-4 text-yellow-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Memes</span>
                </Link>

                {/* Avatars */}
                <Link to="/avatars" title="Avatars" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Users className="h-4 w-4 text-blue-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Avatars</span>
                </Link>

                {/* GIFs */}
                <Link to="/gifs" title="GIFs" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Play className="h-4 w-4 text-green-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">GIFs</span>
                </Link>

                {/* Animations */}
                <Link to="/animations" title="Animations" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Clapperboard className="h-4 w-4 text-orange-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Animations</span>
                </Link>

                {/* Banners */}
                <Link to="/banners" title="Banners" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Frame className="h-4 w-4 text-sky-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Banners</span>
                </Link>

                {/* Coloring */}
                <Link to="/coloring-pages" title="Coloring" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <Paintbrush className="h-4 w-4 text-teal-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Coloring</span>
                </Link>

                {/* Cards */}
                <Link to="/cards" title="Cards" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-white/70 dark:bg-white/10 hover:bg-white dark:hover:bg-white/20 shadow-sm flex items-center justify-center group-hover:scale-110 transition-all duration-200">
                    <CreditCard className="h-4 w-4 text-indigo-500" />
                  </div>
                  <span className="text-[9px] font-semibold text-gray-500 dark:text-gray-400 leading-tight">Cards</span>
                </Link>

                {/* Games */}
                <Link to="/games" title="Games" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-violet-600 via-fuchsia-500 to-pink-500 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Gamepad2 className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-violet-600 dark:text-violet-400 leading-tight">Games</span>
                </Link>

                {/* Magazine — highlighted */}
                <Link to="/magazine" title="Magazine" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-rose-500 to-orange-500 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Newspaper className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-rose-600 dark:text-rose-400 leading-tight">Magazine</span>
                </Link>

                {/* Nostr */}
                <Link to="/feed" title="Nostr" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-violet-500 to-purple-600 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Rss className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-violet-600 dark:text-violet-400 leading-tight">Nostr</span>
                </Link>

                {/* Studio */}
                <Link to="/studio" title="Studio" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-purple-500 to-pink-500 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Wand2 className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-purple-600 dark:text-purple-400 leading-tight">Studio</span>
                </Link>

                {/* Print */}
                <Link to="/print" title="Print" className="flex flex-col items-center gap-0.5 group">
                  <div className="w-9 h-9 rounded-lg bg-gradient-to-br from-gray-600 to-gray-800 shadow-md flex items-center justify-center group-hover:scale-110 group-hover:shadow-lg transition-all duration-200">
                    <Printer className="h-4 w-4 text-white" />
                  </div>
                  <span className="text-[9px] font-bold text-gray-600 dark:text-gray-400 leading-tight">Print</span>
                </Link>

                </div>{/* end icon row */}
              </div>{/* end scroll container */}
            </div>
          </div>
          {/* Mobile scroll hint */}
          <p className="sm:hidden text-center text-[10px] text-rose-400 dark:text-rose-500 mt-1.5">
            ← scroll for more options
          </p>
        </div>

        {/* Product lineup — above the thumbnails (admin: Homepage Settings → Lineup) */}
        {settingsReady && <ProductLineup settings={homepageSettings?.lineup} />}

        {/* Pinned grid tiles — always the first thing in the homepage grid */}
        {settingsReady && (gridTiles.length > 0 || viewMode === 'grid') && (
          <div className="mb-16">
            <PhotoGrid tiles={gridTiles} />
          </div>
        )}

        {/* Conditional Content Based on View Mode */}
        {settingsLoading && !homepageSettings && (
          /* Settings still loading on cold start — show a skeleton so the
             page isn't blank until the relay responds and sections appear. */
          <HomepageSectionsSkeleton />
        )}

        {viewMode === 'progress' && settingsReady && (
          /* Art Progress View */
          <div className="mb-16">
            <div className="mb-8">
              <h2 className="text-3xl font-bold mb-2 text-center">Art in Progress</h2>
              <p className="text-gray-600 dark:text-gray-300 text-center">
                Latest creations tagged with #bitpopart
                {selectedArtProgressPosts && selectedArtProgressPosts.length > 0 &&
                  ` (${selectedArtProgressPosts.length} selected)`}
              </p>
            </div>
            <ArtProgressGrid
              posts={artProgressPosts || []}
              isLoading={artProgressLoading}
            />
          </div>
        )}

        {viewMode === 'gallery' && settingsReady && (
          /* Gallery View - Dynamic Sections with inter-section buttons */
          <>
            {orderedSections.map(sectionId => (
              <div key={sectionId}>
                {renderSection(sectionId)}
                <InterSectionButtons buttons={getInterButtons(sectionId)} />
              </div>
            ))}
          </>
        )}

        {/* LEGACY: Featured Nostr Projects Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && featuredNostrProjectsList.length > 0 && isSectionEnabled('nostr-projects') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                <h2 className="text-3xl font-bold mb-2">{getSectionSettings('nostr-projects')?.title || 'Nostr Projects'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('nostr-projects')?.subtitle || 'Join collaborative art - Select an image & pay in sats'}
                </p>
              </div>
              <Button variant="outline" asChild>
                <Link to="/nostr-projects" className="flex items-center space-x-2">
                  <Users className="h-4 w-4" />
                  <span>View All</span>
                  <ArrowRight className="h-4 w-4" />
                </Link>
              </Button>
            </div>

            <div className="grid md:grid-cols-3 gap-6">
              {featuredNostrProjectsList.map((project, index) => (
                <Card
                  key={project.id}
                  className="group overflow-hidden cursor-pointer hover:shadow-2xl transition-all duration-300 bg-white dark:bg-gray-800 animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 100}ms` }}
                  onClick={() => window.location.href = `/nostr-projects/${project.id}`}
                >
                  {/* Image Grid Preview */}
                <div className="relative h-56 overflow-hidden bg-gradient-to-br from-orange-100 to-pink-100 dark:from-orange-900/20 dark:to-pink-900/20">
                    <div className="grid grid-cols-2 gap-1 h-full p-2">
                      {project.images.slice(0, 4).map((img, imgIndex) => (
                        <div key={imgIndex} className="relative overflow-hidden rounded-lg">
                          <img
                            src={img}
                            alt=""
                            className="w-full h-full object-cover group-hover:scale-110 transition-transform duration-500"
                          />
                        </div>
                      ))}
                    </div>
                    <div className="absolute inset-0 bg-gradient-to-t from-black/60 via-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                  </div>

                  {/* Content */}
                  <CardHeader>
                    <CardTitle className="text-xl group-hover:text-orange-600 transition-colors flex items-center justify-between">
                      <span className="truncate">{project.title}</span>
                      <Badge variant="default" className="gap-1 shrink-0">
                        <Zap className="h-3 w-3" />
                        {project.price_sats.toLocaleString()}
                      </Badge>
                    </CardTitle>
                    <CardDescription className="line-clamp-2">
                      {project.description}
                    </CardDescription>
                    <div className="flex items-center gap-2 pt-2">
                      <Badge variant="outline" className="gap-1 text-xs">
                        <Sparkles className="h-3 w-3" />
                        {project.images.length} images
                      </Badge>
                    </div>
                  </CardHeader>
                </Card>
              ))}
            </div>
          </div>
        )}

        {/* LEGACY: Featured Projects Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && featuredProjects && featuredProjects.length > 0 && isSectionEnabled('projects') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                <h2 className="text-3xl font-bold mb-2">{getSectionSettings('projects')?.title || 'Projects'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('projects')?.subtitle || 'By BitPopArt'}
                </p>
              </div>
              <Button variant="outline" asChild>
                <Link to="/projects" className="flex items-center space-x-2">
                  <FolderKanban className="h-4 w-4" />
                  <span>View All</span>
                  <ArrowRight className="h-4 w-4" />
                </Link>
              </Button>
            </div>

            <div className="grid md:grid-cols-3 gap-6">
              {featuredProjects.map((project, index) => {
                const handleClick = () => {
                  if (project.url) {
                    if (project.url.startsWith('http')) {
                      window.open(project.url, '_blank');
                    } else {
                      window.location.href = project.url;
                    }
                  }
                };

                return (
                  <Card
                    key={project.id}
                    className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden animate-in fade-in slide-in-from-bottom-4"
                    style={{ animationDelay: `${index * 100}ms` }}
                    onClick={handleClick}
                  >
                    {/* Project Image */}
                    {project.thumbnail ? (
                      <div className="aspect-square relative overflow-hidden">
                        <img
                          src={project.thumbnail}
                          alt={project.name}
                          className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
                        />
                        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                      </div>
                    ) : (
                      <div className="aspect-square relative overflow-hidden bg-gradient-to-br from-orange-100 via-pink-100 to-yellow-100 dark:from-orange-900/20 dark:via-pink-900/20 dark:to-yellow-900/20 flex items-center justify-center">
                        <FolderKanban className="h-12 w-12 text-orange-400 dark:text-orange-500" />
                      </div>
                    )}

                    <CardHeader className="pb-3">
                      <div className="flex items-center space-x-2">
                        <FolderKanban className="h-4 w-4 text-orange-600" />
                        <CardTitle className="text-sm font-semibold truncate">
                          {project.name}
                        </CardTitle>
                      </div>
                      <div className="flex items-center space-x-1 text-xs text-muted-foreground">
                        <span>by BitPopArt</span>
                      </div>
                    </CardHeader>
                    <CardContent className="pt-0">
                      <div className="text-sm text-gray-600 dark:text-gray-300 mb-3 line-clamp-2">
                        {project.description.substring(0, 80)}...
                      </div>
        <div className="flex items-center text-orange-600 group-hover:text-orange-700 transition-colors">
                        <span className="text-xs font-medium">View project</span>
                        <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
                      </div>
                    </CardContent>
                  </Card>
                );
              })}
            </div>
          </div>
        )}

        {/* LEGACY: Featured Art Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && !artworksError && featuredArtworksList && featuredArtworksList.length > 0 && isSectionEnabled('art') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                <h2 className="text-3xl font-bold mb-2">{getSectionSettings('art')?.title || 'Art'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('art')?.subtitle || 'Browse artwork gallery'}
                </p>
              </div>
              <Button variant="outline" asChild>
                <Link to="/art" className="flex items-center space-x-2">
                  <Palette className="h-4 w-4" />
                  <span>Browse Gallery</span>
                  <ArrowRight className="h-4 w-4" />
                </Link>
              </Button>
            </div>

          {artworksError && (
            <Card className="border-dashed border-orange-200 dark:border-orange-800 bg-orange-50/50 dark:bg-orange-900/10">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <Palette className="h-8 w-8 mx-auto text-orange-500" />
                  <div>
                    <CardTitle className="text-orange-600 dark:text-orange-400 mb-2 text-lg">
                      Unable to Load Artworks
                    </CardTitle>
                    <CardDescription>
                      Try switching to a different relay to discover artworks.
                    </CardDescription>
                  </div>
                  <RelaySelector className="w-full" />
                </div>
              </CardContent>
            </Card>
          )}

          {artworksLoading && (
            <div className="grid md:grid-cols-3 gap-6">
              {Array.from({ length: 3 }).map((_, i) => (
                <ThumbnailSkeleton key={i} />
              ))}
            </div>
          )}

          {featuredArtworksList.length === 0 && !artworksLoading && !artworksError && (
            <Card className="border-dashed">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <Palette className="h-8 w-8 mx-auto text-gray-400" />
                  <div>
                    <CardTitle className="mb-2">No Artworks Found</CardTitle>
                    <CardDescription>
                      No artworks found yet. Try switching to a different relay or explore the art gallery!
                    </CardDescription>
                  </div>
                  <div className="flex flex-col sm:flex-row gap-2">
                    <RelaySelector className="flex-1" />
                    <Button size="sm" asChild>
                      <Link to="/art">Browse Gallery</Link>
                    </Button>
                  </div>
                </div>
              </CardContent>
            </Card>
          )}

          {featuredArtworksList.length > 0 && (
            <div className="grid md:grid-cols-3 gap-6">
              {featuredArtworksList.map((artwork, index) => (
                <Link
                  key={artwork.id}
                  to={`/art/${artwork.id}`}
                  className="block animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 100}ms` }}
                >
                  <ArtworkThumbnail artwork={artwork} />
                </Link>
              ))}
            </div>
          )}
          </div>
        )}

        {/* LEGACY: Latest Cards Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && isSectionEnabled('cards') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                  <h2 className="text-3xl font-bold mb-2">{getSectionSettings('cards')?.title || 'Cards'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('cards')?.subtitle || 'Send a positive vibe to someone'}
                </p>
              </div>
              <Button variant="outline" asChild>
                <Link to="/cards" className="flex items-center space-x-2">
                  <CreditCard className="h-4 w-4" />
                  <span>Browse All</span>
                  <ArrowRight className="h-4 w-4" />
                </Link>
              </Button>
            </div>

          {cardsError && (
            <Card className="border-dashed border-blue-200 dark:border-blue-800 bg-blue-50/50 dark:bg-blue-900/10">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <CreditCard className="h-8 w-8 mx-auto text-blue-500" />
                  <div>
                    <CardTitle className="text-blue-600 dark:text-blue-400 mb-2 text-lg">
                      Unable to Load Cards
                    </CardTitle>
                    <CardDescription>
                      Try switching to a different relay to discover cards.
                    </CardDescription>
                  </div>
                  <RelaySelector className="w-full" />
                </div>
              </CardContent>
            </Card>
          )}

          {cardsLoading && (
            <div className="grid md:grid-cols-3 gap-6">
              {Array.from({ length: 3 }).map((_, i) => (
                <ThumbnailSkeleton key={i} />
              ))}
            </div>
          )}

          {latestCards && latestCards.length === 0 && (
            <Card className="border-dashed">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <CreditCard className="h-8 w-8 mx-auto text-gray-400" />
                  <div>
                    <CardTitle className="mb-2">No Cards Found</CardTitle>
                    <CardDescription>
                      No cards found yet. Try switching to a different relay or create the first card!
                    </CardDescription>
                  </div>
                  <div className="flex flex-col sm:flex-row gap-2">
                    <RelaySelector className="flex-1" />
                    <Button size="sm" asChild>
                      <Link to="/cards">Send Card</Link>
                    </Button>
                  </div>
                </div>
              </CardContent>
            </Card>
          )}

          {latestCards && latestCards.length > 0 && (
            <div className="grid md:grid-cols-3 gap-6">
              {latestCards.map((card, index) => {
                const naddr = nip19.naddrEncode({
                  identifier: card.id,
                  pubkey: card.event.pubkey,
                  kind: card.event.kind,
                });

                return (
                  <Link
                    key={card.id}
                    to={`/card/${naddr}`}
                    className="block animate-in fade-in slide-in-from-bottom-4"
                    style={{ animationDelay: `${index * 100}ms` }}
                  >
                    <CardThumbnail card={card} />
                  </Link>
                );
              })}
            </div>
          )}
          </div>
        )}

        {/* LEGACY: Custom Pages Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && featuredPagesList.length > 0 && isSectionEnabled('pages') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                <h2 className="text-3xl font-bold mb-2">{getSectionSettings('pages')?.title || 'Pages'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('pages')?.subtitle || 'Explore custom content'}
                </p>
              </div>
            </div>

            <div className="grid md:grid-cols-3 gap-6">
              {featuredPagesList.map((page, index) => (
                <Link
                  key={page.id}
                  to={`/${page.id}`}
                  className="block animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 100}ms` }}
                >
                  <Card className="hover:shadow-lg transition-all duration-300 cursor-pointer bg-white/80 dark:bg-gray-800/80 backdrop-blur-sm group overflow-hidden">
                    {page.header_image && (
                      <div className="aspect-video relative overflow-hidden">
                        <img
                          src={page.header_image}
                          alt={page.title}
                          className="w-full h-full object-cover group-hover:scale-105 transition-transform duration-300"
                          onError={(e) => {
                            const container = e.currentTarget.parentElement;
                            if (container) {
                              container.style.display = 'none';
                            }
                          }}
                        />
                        <div className="absolute inset-0 bg-gradient-to-t from-black/20 to-transparent opacity-0 group-hover:opacity-100 transition-opacity duration-300" />
                      </div>
                    )}
                    <CardHeader className="pb-3">
                      <div className="flex items-center space-x-2">
                        <FileText className="h-4 w-4 text-teal-600" />
                        <CardTitle className="text-sm font-semibold truncate">
                          {page.title}
                        </CardTitle>
                      </div>
                    </CardHeader>
                    <CardContent className="pt-0">
                      <div className="flex items-center text-teal-600 group-hover:text-teal-700 transition-colors">
                        <span className="text-xs font-medium">View page</span>
                        <ArrowRight className="h-3 w-3 ml-1 group-hover:translate-x-1 transition-transform" />
                      </div>
                    </CardContent>
                  </Card>
                </Link>
              ))}
            </div>
          </div>
        )}

        {/* LEGACY: Latest Updates Section (keep as fallback) */}
        {LEGACY_HOME_SECTIONS_ENABLED && isSectionEnabled('news') && (
          <div className="mb-16">
            <div className="flex items-center justify-between mb-8">
              <div>
                <h2 className="text-3xl font-bold mb-2">{getSectionSettings('news')?.title || 'Nostr News'}</h2>
                <p className="text-gray-600 dark:text-gray-300">
                  {getSectionSettings('news')?.subtitle || 'From BitPopArt'}
                </p>
              </div>
              <Button variant="outline" asChild>
                <Link to="/feed" className="flex items-center space-x-2">
                  <Rss className="h-4 w-4" />
                  <span>View All</span>
                  <ArrowRight className="h-4 w-4" />
                </Link>
              </Button>
            </div>

          {notesError && (
            <Card className="border-dashed border-orange-200 dark:border-orange-800 bg-orange-50/50 dark:bg-orange-900/10">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <MessageSquare className="h-8 w-8 mx-auto text-orange-500" />
                  <div>
                    <CardTitle className="text-orange-600 dark:text-orange-400 mb-2 text-lg">
                      Unable to Load Updates
                    </CardTitle>
                    <CardDescription>
                      Try switching to a different relay to see the latest updates.
                    </CardDescription>
                  </div>
                  <RelaySelector className="w-full" />
                </div>
              </CardContent>
            </Card>
          )}

          {notesLoading && (
            <div className="grid md:grid-cols-3 gap-6">
              {Array.from({ length: 3 }).map((_, i) => (
                <ThumbnailSkeleton key={i} />
              ))}
            </div>
          )}

          {adminNotes && adminNotes.length === 0 && (
            <Card className="border-dashed">
              <CardContent className="py-8 px-6 text-center">
                <div className="max-w-sm mx-auto space-y-4">
                  <MessageSquare className="h-8 w-8 mx-auto text-gray-400" />
                  <div>
                    <CardTitle className="mb-2">No Updates Found</CardTitle>
                    <CardDescription>
                      No recent updates found. Try switching to a different relay.
                    </CardDescription>
                  </div>
                  <RelaySelector className="w-full" />
                </div>
              </CardContent>
            </Card>
          )}

          {adminNotes && adminNotes.length > 0 && (
            <div className="grid md:grid-cols-3 gap-6">
              {adminNotes.map((note, index) => (
                <Link
                  key={note.id}
                  to="/feed"
                  className="block animate-in fade-in slide-in-from-bottom-4"
                  style={{ animationDelay: `${index * 100}ms` }}
                >
                  <NoteThumbnail event={note} />
                </Link>
              ))}
            </div>
          )}
          </div>
        )}



        {/* Footer */}
        <div className="text-center mt-16 text-sm text-gray-500 dark:text-gray-400">
          <p>Nostr & BitPopArt {new Date().getFullYear()}</p>
        </div>
      </div>
    </div>
  );
};

export default Index;