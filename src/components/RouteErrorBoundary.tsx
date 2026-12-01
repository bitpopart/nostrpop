import { Component, type ErrorInfo, type ReactNode } from 'react';
import { isChunkError, recoverFromChunkError } from '@/lib/chunkRecovery';

interface Props {
  children: ReactNode;
  /** Changing this (for example the current path) clears a previous error. */
  resetKey?: string;
}

interface State {
  error: Error | null;
  resetKey?: string;
}

/**
 * Keeps one broken page from turning the whole site into a white screen.
 * A page file that fails to load triggers a one-time cache clear + reload;
 * anything else shows a friendly message with a reload button.
 */
export class RouteErrorBoundary extends Component<Props, State> {
  state: State = { error: null, resetKey: this.props.resetKey };

  static getDerivedStateFromError(error: Error): Partial<State> {
    return { error };
  }

  static getDerivedStateFromProps(props: Props, state: State): Partial<State> | null {
    if (props.resetKey !== state.resetKey) return { error: null, resetKey: props.resetKey };
    return null;
  }

  componentDidCatch(error: Error, info: ErrorInfo) {
    console.error('Page error:', error, info.componentStack);
    if (isChunkError(error)) void recoverFromChunkError();
  }

  render() {
    if (!this.state.error) return this.props.children;
    const chunk = isChunkError(this.state.error);
    return (
      <div className="flex min-h-[60vh] flex-col items-center justify-center gap-4 px-6 text-center">
        <img src="/bitpopart-logo.png" alt="" width={56} height={56} className="rounded-full" />
        <h1 className="text-xl font-bold">{chunk ? 'A newer version is ready' : 'This page hit a snag'}</h1>
        <p className="max-w-md text-sm text-muted-foreground">
          {chunk
            ? 'The page files changed while you were away. Reload to get the latest.'
            : 'Something went wrong while showing this page. Reloading usually fixes it.'}
        </p>
        <div className="flex gap-3">
          <button
            type="button"
            className="rounded-full bg-orange-500 px-5 py-2 text-sm font-bold text-white hover:bg-orange-600"
            onClick={() => { void recoverFromChunkError().then((ok) => { if (!ok) window.location.reload(); }); }}
          >
            Reload
          </button>
          <a href="/" className="rounded-full border px-5 py-2 text-sm font-bold">Home</a>
        </div>
      </div>
    );
  }
}
