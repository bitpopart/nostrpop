import { useMemo, useState } from 'react';
import { Link } from 'react-router-dom';
import '@fontsource/press-start-2p/latin-400.css';
import { cn } from '@/lib/utils';
import {
  CATEGORY_LABEL,
  lineupImage,
  resolveLineup,
  resolveLineupLink,
  type LineupCategory,
  type LineupItem,
  type LineupSettings,
} from '@/lib/homepageLineup';

const PIXEL = { fontFamily: "'Press Start 2P', monospace" } as const;

const CHIP: Record<LineupCategory, string> = {
  zap: 'text-amber-700 bg-amber-100 border-amber-700',
  build: 'text-teal-700 bg-teal-100 border-teal-700',
  collect: 'text-pink-700 bg-pink-100 border-pink-700',
  art: 'text-red-600 bg-red-100 border-red-600',
  media: 'text-violet-700 bg-violet-100 border-violet-700',
  games: 'text-emerald-700 bg-emerald-100 border-emerald-700',
};

const CARD_BASE =
  'flex flex-col overflow-hidden rounded-[22px] border-[1.5px] border-neutral-200 bg-white text-neutral-900 shadow-sm';

function CardBody({ item }: { item: LineupItem }) {
  const linked = !!resolveLineupLink(item.url);
  return (
    <>
      <div className={cn('flex items-center justify-center p-5 sm:p-6', item.wide ? 'h-48 sm:h-60' : 'h-36 sm:h-44')}>
        <img
          src={lineupImage(item)}
          alt={item.name}
          loading="lazy"
          decoding="async"
          className="h-full w-full object-contain"
        />
      </div>
      <div className="mt-auto flex flex-col gap-2 border-t border-neutral-100 px-4 pb-4 pt-3 sm:px-5">
        <div className="flex flex-wrap items-center gap-x-2.5 gap-y-1.5">
          <span className={cn('rounded-full border-[1.5px] px-2.5 py-[3px] text-[10px] font-bold uppercase tracking-[0.16em]', CHIP[item.category])}>
            {CATEGORY_LABEL[item.category]}
          </span>
          <span className="text-[13px] leading-tight sm:text-[15px]" style={PIXEL}>{item.name}</span>
          {item.sub && <span className="text-[8px] leading-tight text-neutral-500 sm:text-[9px]" style={PIXEL}>{item.sub}</span>}
        </div>
        <p className="min-h-[2.6em] text-[13px] leading-snug text-neutral-600 sm:text-sm">{item.blurb}</p>
        <span className={cn('text-[13px] font-bold', linked ? 'text-orange-600' : 'text-neutral-400')}>
          {linked ? 'Open →' : 'Link soon'}
        </span>
      </div>
    </>
  );
}

function LineupCard({ item }: { item: LineupItem }) {
  const link = resolveLineupLink(item.url);
  const wide = item.wide ? 'col-span-2' : '';
  const interactive =
    'transition-all duration-200 hover:-translate-y-1 hover:border-orange-500 hover:shadow-lg focus-visible:-translate-y-1 focus-visible:border-orange-500 focus-visible:outline-none';

  if (!link) {
    return (
      <div className={cn(CARD_BASE, wide)} data-cat={item.category}>
        <CardBody item={item} />
      </div>
    );
  }
  if (link.kind === 'internal' && item.target === 'same') {
    return (
      <Link to={link.to} className={cn(CARD_BASE, interactive, wide)} data-cat={item.category}>
        <CardBody item={item} />
      </Link>
    );
  }
  const href = link.kind === 'internal' ? link.to : link.href;
  const newTab = item.target === 'new';
  return (
    <a
      href={href}
      target={newTab ? '_blank' : undefined}
      rel={newTab ? 'noopener noreferrer' : undefined}
      className={cn(CARD_BASE, interactive, wide)}
      data-cat={item.category}
    >
      <CardBody item={item} />
    </a>
  );
}

/** Product lineup grid shown above the photo tiles on the homepage. */
export function ProductLineup({ settings }: { settings?: Partial<LineupSettings> | null }) {
  const lineup = useMemo(() => resolveLineup(settings), [settings]);
  const [filter, setFilter] = useState<'all' | LineupCategory>('all');

  const items = lineup.items.filter((i) => i.enabled);
  const categories = (['collect', 'zap', 'build', 'art', 'media', 'games'] as LineupCategory[]).filter((c) => items.some((i) => i.category === c));

  if (!lineup.enabled || items.length === 0) return null;

  const shown = filter === 'all' ? items : items.filter((i) => i.category === filter);

  return (
    <section aria-label="Product lineup" className="mb-12">
      {categories.length > 1 && (
        <div className="mb-4 flex flex-wrap justify-end gap-2">
          {(['all', ...categories] as const).map((c) => (
            <button
              key={c}
              type="button"
              onClick={() => setFilter(c)}
              className={cn(
                'rounded-full border-[1.5px] px-4 py-1.5 text-[13px] font-bold transition-colors',
                filter === c
                  ? 'border-neutral-900 bg-neutral-900 text-white'
                  : 'border-neutral-200 bg-white text-neutral-900 hover:border-orange-500',
              )}
            >
              {c === 'all' ? 'All' : CATEGORY_LABEL[c]}
            </button>
          ))}
        </div>
      )}
      <div className="grid grid-flow-dense grid-cols-2 gap-3 sm:gap-5 lg:grid-cols-4">
        {shown.map((item) => (
          <LineupCard key={item.id} item={item} />
        ))}
        {filter === 'all' && lineup.showSoonCard && (
          <div className="flex flex-col overflow-hidden rounded-[22px] border-2 border-dashed border-neutral-300">
            <div className="flex h-36 items-center justify-center text-6xl font-light text-neutral-300 sm:h-44">+</div>
            <div className="mt-auto flex flex-col gap-2 px-4 pb-4 pt-3 sm:px-5">
              <div className="flex items-center gap-2.5">
                <span className="rounded-full border-[1.5px] border-neutral-400 bg-neutral-100 px-2.5 py-[3px] text-[10px] font-bold uppercase tracking-[0.16em] text-neutral-500">Soon</span>
                <span className="text-[13px] text-neutral-400 sm:text-[15px]" style={PIXEL}>More</span>
              </div>
              <p className="min-h-[2.6em] text-[13px] leading-snug text-neutral-500 sm:text-sm">More drops on the way. Follow along on Nostr.</p>
              <span className="text-[13px] font-bold text-transparent">.</span>
            </div>
          </div>
        )}
      </div>
    </section>
  );
}
