import { useEffect, useRef, useState } from 'react';
import './FirmwareFlasher.css';

type Part = { path: string; offset: number; sha256?: string; gz?: boolean; rawSha256?: string };
type Manifest = { version: string; parts: Part[] };
type Phase = 'idle' | 'connecting' | 'flashing' | 'done' | 'error';

function isManifest(v: unknown): v is Manifest {
  if (typeof v !== 'object' || v === null) return false;
  const m = v as { version?: unknown; parts?: unknown };
  return (
    typeof m.version === 'string' &&
    Array.isArray(m.parts) &&
    m.parts.length > 0 &&
    m.parts.every((p) => {
      const q = p as { path?: unknown; offset?: unknown };
      return typeof q.path === 'string' && typeof q.offset === 'number';
    })
  );
}

async function sha256Hex(data: Uint8Array<ArrayBuffer>): Promise<string> {
  const buf = await crypto.subtle.digest('SHA-256', data);
  return Array.from(new Uint8Array(buf), (b) => b.toString(16).padStart(2, '0')).join('');
}

async function gunzip(data: Uint8Array<ArrayBuffer>): Promise<Uint8Array<ArrayBuffer>> {
  const stream = new Blob([data]).stream().pipeThrough(new DecompressionStream('gzip'));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

function parseOffset(text: string): number | null {
  const t = text.trim().toLowerCase();
  if (!/^(0x[0-9a-f]+|\d+)$/.test(t)) return null;
  const n = t.startsWith('0x') ? parseInt(t.slice(2), 16) : parseInt(t, 10);
  return Number.isFinite(n) && n >= 0 ? n : null;
}

/**
 * Web flasher for the BitBot series. Uses the browser's Web Serial API
 * through esptool-js, so nothing is installed and nothing leaves the browser.
 */
export type FlasherProps = {
  /** Shown in the texts, for example "MiniBit". */
  name: string;
  /** Manifest with the official build: { version, parts: [{ path, offset }] }. */
  manifestUrl: string;
  /** Folder the manifest's part paths are relative to, with a trailing slash. */
  assetBase: string;
  /** Only chips whose name matches are written to. */
  chip: RegExp;
  /** Human wording of the accepted chip, for example "an ESP32-S3". */
  chipLabel: string;
};

export function FirmwareFlasher({ name, manifestUrl, assetBase, chip: chipRe, chipLabel }: FlasherProps) {
  const supported = typeof navigator !== 'undefined' && 'serial' in navigator;
  const [manifest, setManifest] = useState<Manifest | null>(null);
  const [manifestChecked, setManifestChecked] = useState(false);
  const [file, setFile] = useState<File | null>(null);
  const [offsetText, setOffsetText] = useState('0x0');
  const [eraseAll, setEraseAll] = useState(false);
  const [phase, setPhase] = useState<Phase>('idle');
  const [progress, setProgress] = useState(0);
  const [message, setMessage] = useState('');
  const [log, setLog] = useState<string[]>([]);
  const logRef = useRef<HTMLPreElement>(null);

  useEffect(() => {
    const ctl = new AbortController();
    fetch(manifestUrl, { signal: ctl.signal, cache: 'no-cache' })
      .then((r) => (r.ok ? r.json() : null))
      .then((j: unknown) => {
        if (isManifest(j)) setManifest(j);
      })
      .catch(() => undefined)
      .finally(() => setManifestChecked(true));
    return () => ctl.abort();
  }, [manifestUrl]);

  useEffect(() => {
    const el = logRef.current;
    if (el) el.scrollTop = el.scrollHeight;
  }, [log]);

  const busy = phase === 'connecting' || phase === 'flashing';
  const addLog = (line: string) => setLog((l) => [...l.slice(-199), line]);

  const flash = async (
    parts: { data: Uint8Array; address: number }[],
    label: string,
  ) => {
    setLog([]);
    setProgress(0);
    setMessage('');
    setPhase('connecting');
    let transport: import('esptool-js').Transport | null = null;
    try {
      const { ESPLoader, Transport } = await import('esptool-js');
      const port = await navigator.serial.requestPort();
      transport = new Transport(port, false);
      const loader = new ESPLoader({
        transport,
        baudrate: 460800,
        terminal: {
          clean: () => setLog([]),
          writeLine: (d: string) => addLog(d),
          write: (d: string) => addLog(d),
        },
      });
      const chip = await loader.main();
      addLog(`Connected: ${chip}`);
      if (!chipRe.test(chip)) {
        throw new Error(`This is ${chip}. ${name} uses ${chipLabel}, so nothing was written.`);
      }
      setPhase('flashing');
      addLog(`Writing ${label} ...`);
      await loader.writeFlash({
        fileArray: parts,
        flashMode: 'keep',
        flashFreq: 'keep',
        flashSize: 'keep',
        eraseAll,
        compress: true,
        reportProgress: (i, written, total) => {
          const done = (i + written / total) / parts.length;
          setProgress(Math.round(done * 100));
        },
      });
      await loader.after('hard_reset');
      setProgress(100);
      setPhase('done');
      setMessage(`Done. ${name} restarts with the new firmware. You can unplug it now.`);
    } catch (e) {
      setPhase('error');
      const text = e instanceof Error ? e.message : String(e);
      setMessage(
        /No port selected|cancel/i.test(text)
          ? `No device chosen. Pick ${name} in the list to continue.`
          : `${text} If ${name} is not found, hold the BOOT button while plugging in USB, then try again.`,
      );
    } finally {
      try {
        await transport?.disconnect();
      } catch {
        /* already closed */
      }
    }
  };

  const flashOfficial = async () => {
    if (!manifest) return;
    try {
      const parts = await Promise.all(
        manifest.parts.map(async (p) => {
          const r = await fetch(`${assetBase}${p.path}`);
          if (!r.ok) throw new Error(`Could not download ${p.path}.`);
          let data: Uint8Array<ArrayBuffer> = new Uint8Array(await r.arrayBuffer());
          if (p.sha256 && (await sha256Hex(data)) !== p.sha256) {
            throw new Error(`Checksum does not match for ${p.path}. Nothing was written.`);
          }
          if (p.gz) {
            data = await gunzip(data);
            if (p.rawSha256 && (await sha256Hex(data)) !== p.rawSha256) {
              throw new Error(`Unpacked ${p.path} does not match its checksum. Nothing was written.`);
            }
          }
          return { data, address: p.offset };
        }),
      );
      await flash(parts, `official firmware ${manifest.version}`);
    } catch (e) {
      setPhase('error');
      setMessage(e instanceof Error ? e.message : String(e));
    }
  };

  const flashOwn = async () => {
    const address = parseOffset(offsetText);
    if (!file) return;
    if (address === null) {
      setPhase('error');
      setMessage('The offset must be a number like 0x0 or 0x10000.');
      return;
    }
    const data = new Uint8Array(await file.arrayBuffer());
    await flash([{ data, address }], file.name);
  };

  if (!supported) {
    return (
      <div className="flash">
        <p className="fnote">
          Flashing needs Chrome or Edge on a computer (Web Serial). This browser does not offer it. Open this page in
          Chrome or Edge, plug {name} in with USB-C and come back.
        </p>
      </div>
    );
  }

  return (
    <div className="flash">
      <ol className="fsteps">
        <li>Plug {name} into your computer with USB-C.</li>
        <li>Press a button below and choose {name} in the list that opens.</li>
        <li>Wait until it says Done. Do not unplug while it writes.</li>
      </ol>

      <div className="fbox">
        <div className="fh">Official firmware</div>
        {manifest ? (
          <>
            <div className="fd">Version {manifest.version}</div>
            <button className="fbtn" disabled={busy} onClick={flashOfficial}>
              Flash {name}
            </button>
          </>
        ) : (
          <div className="fd">
            {manifestChecked
              ? 'No official build is published yet. You can still flash your own file below.'
              : 'Checking for the latest build ...'}
          </div>
        )}
      </div>

      <div className="fbox">
        <div className="fh">Your own firmware</div>
        <div className="fd">
          Choose a .bin file. A merged image (for example firmware.factory.bin) goes to 0x0. For separate files, flash
          one at a time with its offset.
        </div>
        <div className="frow">
          <input
            type="file"
            accept=".bin,application/octet-stream"
            onChange={(e) => setFile(e.target.files?.[0] ?? null)}
            disabled={busy}
            aria-label="Firmware file"
          />
          <label className="foff">
            offset
            <input
              type="text"
              value={offsetText}
              onChange={(e) => setOffsetText(e.target.value)}
              disabled={busy}
              spellCheck={false}
              aria-label="Flash offset"
            />
          </label>
          <button className="fbtn" disabled={busy || !file} onClick={flashOwn}>
            Flash file
          </button>
        </div>
      </div>

      <label className="fchk">
        <input type="checkbox" checked={eraseAll} onChange={(e) => setEraseAll(e.target.checked)} disabled={busy} />
        Erase all flash first (wipes saved settings)
      </label>

      {phase !== 'idle' && (
        <div className="fstat" role="status" aria-live="polite">
          <div className="fbar">
            <span style={{ width: `${progress}%` }} />
          </div>
          <div className={`fmsg ${phase}`}>
            {phase === 'connecting' && 'Connecting ...'}
            {phase === 'flashing' && `Writing ${progress}%`}
            {(phase === 'done' || phase === 'error') && message}
          </div>
          {log.length > 0 && <pre ref={logRef}>{log.join('\n')}</pre>}
        </div>
      )}
    </div>
  );
}
