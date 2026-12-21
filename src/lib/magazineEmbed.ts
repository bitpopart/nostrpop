// Shared embedding helpers for the read-only BitPopArt magazine.
//
// The magazine is a self-contained HTML document (POP MAGAZINE) loaded into a
// sandboxed <iframe> via srcDoc. Inside that document sits an in-place visual
// editor ("✎ EDIT" button + edit bar with drag/resize/move + contenteditable).
// Nobody — owner included — should be able to edit the live magazine; it is
// updated only by uploading a new version at /magazine.
//
// This module ships a site-layer NEUTRALIZER: it hides/removes the editor UI and
// forces editing off no matter which published version of the HTML is live. It
// is injected at embed time (so the site controls the document string), and is
// shared by both the /magazine page and the in-app reader.

export const MAGAZINE_SLUG = 'magazine';

// Shared cache for fetched magazine HTML across renders/navigation.
export const magazineHtmlCache = new Map<string, string>();

const HTML_FILE_RE = /\.html?(\?|$)/i;

/** Does the URL point at a Blossom/remote HTML document we can inline? */
export function isRemoteHtmlUrl(url?: string | null): boolean {
  return !!url && HTML_FILE_RE.test(url);
}

/** Rewrites download/file links in raw HTML so they never navigate the iframe away. */
export function injectDownloadScript(html: string): string {
  const FILE_RE = /\.(pdf|zip|docx?|xlsx?|pptx?|mp4|mp3|png|jpe?g|gif|svg|webp|exe|dmg|apk)(\?|$)/i;
  const rewritten = html.replace(
    /<a\s([^>]*)>/gi,
    (match: string, attrs: string) => {
      const hrefMatch = attrs.match(/href=["']([^"']+)["']/i);
      if (!hrefMatch) return match;
      const href = hrefMatch[1];
      const hasDownload = /\bdownload\b/i.test(attrs);
      if (!hasDownload && !FILE_RE.test(href)) return match;
      const newAttrs = attrs
        .replace(/href=["'][^"']*["']/i, `href="#"`)
        .replace(/\btarget=["'][^"']*["']/i, '');
      return `<a ${newAttrs} data-dl="${href}">`;
    }
  );

  const script = `<script>
(function(){
  function send(u,fn){window.parent.postMessage({type:'__download__',url:u,filename:fn||u.split('?')[0].split('/').pop()||'download'},'*');}
  function ours(h){return h&&!/^(blob:|data:|javascript:|#)/i.test(h);}
  var oc=HTMLAnchorElement.prototype.click;
  HTMLAnchorElement.prototype.click=function(){
    var h=this.href||'';
    if(ours(h)&&(this.hasAttribute('download')||/\\.pdf(\\?|#|$)/i.test(h))){send(h,this.getAttribute('download'));return;}
    return oc.apply(this,arguments);
  };
  var ow=window.open;
  window.open=function(u){
    try{var h=new URL(String(u),document.baseURI).href;if(ours(h)&&/\\.pdf(\\?|#|$)/i.test(h)){send(h);return null;}}catch(_){}
    return ow.apply(window,arguments);
  };
})();
document.addEventListener('click',function(e){
  var a=e.target&&e.target.closest?e.target.closest('a,[data-dl]'):null;
  if(!a)return;
  var u=a.getAttribute('data-dl');
  if(!u){
    var h=a.getAttribute('href')||'';
    if(!h||h.charAt(0)==='#'||/^(javascript|mailto|tel):/i.test(h))return;
    var isDl=a.hasAttribute('download')||/\\.pdf(\\?|#|$)/i.test(h)||/pdf/i.test((a.textContent||'')+' '+(a.className||'')+' '+(a.id||''));
    if(!isDl)return;
    u=a.href;
  }
  e.preventDefault();e.stopImmediatePropagation();
  var fn=a.getAttribute('download')||u.split('?')[0].split('/').pop()||'download';
  window.parent.postMessage({type:'__download__',url:u,filename:fn},'*');
},true);
</script>`;

  if (rewritten.includes('</head>')) return rewritten.replace('</head>', script + '</head>');
  if (rewritten.includes('<body')) return rewritten.replace('<body', script + '<body');
  return script + rewritten;
}

/**
 * Site-layer magazine editor neutralizer.
 *
 * Injects CSS + JS that (1) hide/remove the ✎ EDIT button and editor bar,
 * (2) force the editing class off the stage, (3) strip contenteditable, and
 * (4) no-op the toggle function — so nothing in the document can be edited and
 * no editor UI can surface, regardless of which magazine version is live.
 */
export function injectMagazineReadOnly(html: string): string {
  const guard = `<style>
/* BitPopArt read-only magazine layer — remove editor UI */
.edit-btn{display:none !important}
#editBtn{display:none !important}
.edit-bar{display:none !important}
#editBar{display:none !important}
[contenteditable]{pointer-events:none !important; -webkit-user-select:none; user-select:none;}
</style>
<script>
(function(){
  function neutralize(){
    var i;
    var killers=['.edit-btn','#editBtn','.edit-bar','#editBar','.editBar','.editing-btn'];
    for(i=0;i<killers.length;i++){var e=document.querySelector(killers[i]);if(e)try{e.remove()}catch(_){}}
    var st=document.getElementById('stage');
    if(st)try{st.classList.remove('editing')}catch(_){}
    var c=document.querySelectorAll('[contenteditable]');
    for(i=0;i<c.length;i++){try{var el=c[i];el.removeAttribute('contenteditable');el.contentEditable='false';}catch(_){}}
    try{window.toggleEdit=function(){};}catch(_){}
    try{window.toggleEditor=function(){};}catch(_){}
  }
  try{neutralize();setTimeout(neutralize,800);}catch(_){}
})();
</script>
<script>
/* BitPopArt: every issue's PDF button downloads that issue's hosted PDF */
(function(){
  var PDFS={1:'POP-MAG-001-Nostr.pdf',2:'POP-MAG-002-PopArt.pdf',3:'POP-MAG-003-NODERUNNERS-web.pdf',4:'POP-MAG-004-NEON-POP.pdf',5:'POP-MAG-005-3D-POP-web.pdf',6:'POP-MAG-006-Bitfest.pdf',7:'POP-MAG-007-2026-POP-Recap.pdf'};
  function num(t){var m=/#\\s*0*(\\d{1,2})(?!\\d)/.exec(t||'');return m?parseInt(m[1],10):0;}
  function issueOf(el){
    var n=0,card=el.closest&&el.closest('.ed-card');
    if(card)n=num(card.textContent);
    if(!n&&el.closest&&el.closest('#reader')){
      var rt=document.getElementById('rTitle');n=num(rt&&rt.textContent);
      if(!n)try{if(typeof currentKey!=='undefined'&&typeof EDITIONS!=='undefined'&&EDITIONS[currentKey])n=parseInt(EDITIONS[currentKey].no,10)||0;}catch(_){}
    }
    if(!n){var p=el.parentElement,k=0;while(p&&!n&&k<6){n=num(p.textContent.slice(0,400));p=p.parentElement;k++;}}
    return n;
  }
  window.addEventListener('click',function(e){
    var a=e.target&&e.target.closest?e.target.closest('a.dl,#featPdf,#rPdf,[data-dl]'):null;
    if(!a)return;
    var n=issueOf(a);
    if(!PDFS[n])return;
    e.preventDefault();e.stopImmediatePropagation();
    window.parent.postMessage({type:'__download__',url:'/pop-mag/'+PDFS[n],filename:PDFS[n]},'*');
  },true);
})();
</script>
<script>
/* BitPopArt: the newest issue (#007) is the "Latest Edition" in the hero */
(function(){
  var COVER='/pop-mag/cover-007.jpg',tries=0,done=false;
  function hero(){
    if(done)return true;
    var ks=document.querySelectorAll('.kick'),kick=null,i;
    for(i=0;i<ks.length;i++){if(/latest edition/i.test(ks[i].textContent)){kick=ks[i];break;}}
    if(!kick)return false;
    var sec=kick.closest('section')||kick.parentElement;
    if(!sec||sec.getAttribute('data-issue007'))return true;
    sec.setAttribute('data-issue007','1');
    kick.textContent='\u2605 Latest Edition \u00b7 #007';
    var h=sec.querySelector('h2');if(h)h.innerHTML='2026 <span>POP RECAP</span>';
    var sub=sec.querySelector('.sub');if(sub)sub.textContent='Paint, neon, mystery boxes and a lot of airports.';
    var para=sec.querySelector('p');
    if(para)para.textContent='One year, squeezed into 21 pages. The best of the last six mags, from Nostr and neon to Just B boxes and Bitfest, plus what is coming in 2027. Same Love, Freedom & Joy.';
    var fc=document.getElementById('featuredCover')||(sec.querySelector('img')&&sec.querySelector('img').parentElement);
    if(fc){fc.innerHTML='<img alt="POP MAG #007 2026 POP Recap cover" src="'+COVER+'" style="width:100%;height:auto;display:block;border-radius:inherit">';
      fc.style.cursor='pointer';fc.onclick=function(){window.parent.postMessage({type:'__open_issue__'},'*');};}
    var rb=sec.querySelector('.read-btn');
    if(rb){var nb=rb.cloneNode(true);nb.removeAttribute('onclick');nb.addEventListener('click',function(e){e.preventDefault();window.parent.postMessage({type:'__open_issue__'},'*');});rb.parentNode.replaceChild(nb,rb);}
    done=true;return true;
  }
  var t=setInterval(function(){tries++;if(hero()||tries>=30)clearInterval(t);},350);
})();
</script>
<script>
/* BitPopArt: put the newest issue (#007) on the rack with the other editions */
(function(){
  var COVER='/pop-mag/cover-007.jpg',PDF='/pop-mag/POP-MAG-007-2026-POP-Recap.pdf',tries=0,done=false;
  function say(ok){try{window.parent.postMessage({type:'__rack__',ok:ok},'*')}catch(_){}}
  function add(){
    if(done)return true;
    var rack=document.getElementById('rack')||document.querySelector('.rack');
    if(!rack)return false;
    if(rack.querySelector('[data-issue007]')){done=true;return true;}
    var live=rack.querySelectorAll('.ed-card.live'),all=rack.querySelectorAll('.ed-card');
    var base=live.length?live[live.length-1]:(all.length?all[all.length-1]:null);
    if(!base)return false;
    var c=base.cloneNode(true);
    c.setAttribute('data-issue007','1');c.removeAttribute('onclick');c.removeAttribute('id');
    c.style.cursor='pointer';c.setAttribute('role','button');c.setAttribute('tabindex','0');
    var art=c.querySelector('.cover-art');
    if(art){
      /* the cover already has its title baked in: no text overlays from the cloned card */
      art.innerHTML='<img alt="POP MAG #007 2026 POP Recap cover" src="'+COVER+'" style="position:absolute;left:0;top:0;width:100%;height:100%;object-fit:cover;display:block;margin:0">';
      if(getComputedStyle(art).position==='static')art.style.position='relative';
    }else{
      var img=c.querySelector('img');
      if(img){img.removeAttribute('srcset');img.src=COVER;img.alt='POP MAG #007 2026 POP Recap cover';}
    }
    var w=document.createTreeWalker(c,NodeFilter.SHOW_TEXT),n,list=[];
    while((n=w.nextNode()))list.push(n);
    list.forEach(function(t){
      t.nodeValue=t.nodeValue.replace(/006/g,'007').replace(/BITFEST/ig,'2026 POP RECAP').replace(/A BitPopArt festival report\\.?/ig,'Paint, neon, mystery boxes and a lot of airports.');
    });
    var dls=c.querySelectorAll('a.dl');
    for(var i=0;i<dls.length;i++){dls[i].setAttribute('href','#');dls[i].setAttribute('data-dl',PDF);dls[i].setAttribute('download','POP-MAG-007-2026-POP-Recap.pdf');}
    function open(e){
      if(e.target&&e.target.closest&&e.target.closest('a.dl'))return;
      if(e.type==='keydown'&&e.key!=='Enter'&&e.key!==' ')return;
      e.preventDefault();window.parent.postMessage({type:'__open_issue__'},'*');
    }
    c.addEventListener('click',open);c.addEventListener('keydown',open);
    rack.appendChild(c);done=true;return true;
  }
  var timer=setInterval(function(){
    tries++;
    if(add()){clearInterval(timer);say(true);}
    else if(tries>=30){clearInterval(timer);say(false);}
  },350);
})();
</script>`;

  // Fall back to a safe split point if the usual tags are absent.
  if (html.includes('</body>')) return html.replace('</body>', guard + '</body>');
  if (html.includes('</head>')) return html.replace('</head>', guard + '</head>');
  if (html.includes('<body')) return html.replace('<body', guard + '<body');
  return guard + html;
}

/** Fetches remote HTML (e.g. the magazine from Blossom) with caching + timeout. */
export async function fetchRemoteHtml(url: string): Promise<string | null> {
  const hit = magazineHtmlCache.get(url);
  if (hit !== undefined) return hit;
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 10000);
  try {
    const res = await fetch(url, { signal: controller.signal });
    if (!res.ok) return null;
    const text = await res.text();
    magazineHtmlCache.set(url, text);
    return text;
  } catch {
    return null;
  } finally {
    clearTimeout(timer);
  }
}
/** Clear all in-memory fetched magazine HTML so a freshly published version is re-fetched. */
export function purgeMagazineCache() {
  magazineHtmlCache.clear();
}


/** Magazine PDFs hosted on this site (public/pop-mag). `match` guesses the issue from an old file name. */
const POP_MAG_PDFS: { file: string; match: RegExp }[] = [
  { file: 'POP-MAG-003-NODERUNNERS-web.pdf', match: /(^|\D)0*3(\D|$)|noderunner/i },
  { file: 'POP-MAG-006-Bitfest.pdf', match: /(^|\D)0*6(\D|$)|bitfest/i },
];

/**
 * Saves a remote file under a sensible name. Looks at the file itself rather than
 * the address: hosts often serve PDFs as octet-stream (which saves as .bin), and a
 * wrong path can return the site's own HTML page (which would save as a fake .pdf).
 * Falls back to opening the address in a new tab when it cannot save it.
 */
export async function saveRemoteFile(url: string, filename?: string): Promise<void> {
  try {
    let res = await fetch(url);
    let usedName = '';
    // A PDF address on our own site that returns a web page: the file is probably one of
    // the magazine PDFs hosted in /pop-mag/ under the same file name.
    const first = res.headers.get('content-type') || '';
    const base = url.split('?')[0].split('/').pop() || '';
    if ((!res.ok || /text\/html/i.test(first)) && /\.pdf$/i.test(base)) {
      const dir = `${import.meta.env.BASE_URL || '/'}pop-mag/`;
      const known = POP_MAG_PDFS.find((m) => m.file.toLowerCase() === base.toLowerCase())
        || POP_MAG_PDFS.find((m) => m.match.test(base));
      for (const name of [base, known?.file]) {
        if (!name) continue;
        const alt = await fetch(dir + name);
        if (alt.ok && !/text\/html/i.test(alt.headers.get('content-type') || '')) { res = alt; usedName = name; break; }
      }
    }
    if (!res.ok) throw new Error('download failed');
    const buf = await res.arrayBuffer();
    const isPdf = new TextDecoder().decode(buf.slice(0, 5)) === '%PDF-';
    const ctype = res.headers.get('content-type') || '';
    if (!isPdf && /text\/html/i.test(ctype)) throw new Error('got a web page, not a file');
    let name = (usedName && (!filename || filename === base) ? usedName : filename) || url.split('?')[0].split('/').pop() || 'download';
    if (isPdf && !/\.pdf$/i.test(name)) name = name.replace(/\.[a-z0-9]{1,4}$/i, '') + '.pdf';
    const blob = new Blob([buf], { type: isPdf ? 'application/pdf' : ctype || 'application/octet-stream' });
    const blobUrl = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = blobUrl;
    a.download = name;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(() => URL.revokeObjectURL(blobUrl), 10000);
  } catch {
    window.open(url, '_blank');
  }
}
