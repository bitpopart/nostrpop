import { Link } from 'react-router-dom';
import { Button } from '@/components/ui/button';
import { Blocks, Sparkles } from 'lucide-react';

/** Block + NFT pills, shown under the social icons in the footer. */
export function FooterArtLinks({ className = '' }: { className?: string }) {
  return (
    <div className={`flex items-center gap-2 flex-wrap ${className}`}>
      <Link to="/Block">
        <Button
          variant="ghost"
          size="sm"
          className="h-9 px-3 gap-1.5 rounded-full font-medium text-sm bg-gradient-to-r from-yellow-100 to-orange-100 dark:from-yellow-900/30 dark:to-orange-900/30 hover:from-yellow-200 hover:to-orange-200 dark:hover:from-yellow-900/50 dark:hover:to-orange-900/50 text-orange-600 dark:text-orange-400"
        >
          <Blocks className="h-4 w-4" />
          <span>Block</span>
        </Button>
      </Link>
      <Link to="/NFT">
        <Button
          variant="ghost"
          size="sm"
          className="h-9 px-3 gap-1.5 rounded-full font-medium text-sm bg-gradient-to-r from-orange-100 to-pink-100 dark:from-orange-900/30 dark:to-pink-900/30 hover:from-orange-200 hover:to-pink-200 dark:hover:from-orange-900/50 dark:hover:to-pink-900/50 text-orange-600 dark:text-orange-400"
        >
          <Sparkles className="h-4 w-4" />
          <span>NFT</span>
        </Button>
      </Link>
    </div>
  );
}
