import{j as n,r as c}from"./vendor-react-Boa4e_cT.js";import{d as S,n as U}from"./vendor-nostr-nrnx7nPQ.js";import{a as D}from"./vendor-query--2w0ie8x.js";import{J as R,A as _,B as j,a2 as B}from"./index-2jBNvjTs.js";import{r as F,w as H,g as k,l as O}from"./siteHtml-sDZ2D92c.js";import{d as N,a as C}from"./vendor-router-D0mOqrMg.js";const q="npub1gwa27rpgum8mr9d30msg8cv7kwj2lhav2nvmdwh3wqnsa5vnudxqlta2sz",M=U.decode(q).data;function T(e){const l=`<script id="__frl_bridge__">
(function(){
  var FILE_RE = /\\.(pdf|zip|docx?|xlsx?|pptx?|mp4|mp3|png|jpe?g|gif|svg|webp|exe|dmg|apk)(\\?|$)/i;
  document.addEventListener('click', function(e) {
    var a = e.target && e.target.closest ? e.target.closest('a') : null;
    if (!a) return;
    var href = a.getAttribute('href') || '';
    if (!href) return;
    if (href.charAt(0) === '#') {
      // In a srcdoc frame a bare #anchor resolves against the parent URL and
      // loads the whole site inside the frame, so scroll within the page.
      e.preventDefault(); e.stopImmediatePropagation();
      var id = '';
      try { id = decodeURIComponent(href.slice(1)); } catch (err) { id = href.slice(1); }
      var el = id ? (document.getElementById(id) || document.getElementsByName(id)[0]) : null;
      if (el && el.scrollIntoView) el.scrollIntoView({ behavior: 'smooth' });
      else if (!id || id === 'top') window.scrollTo({ top: 0, behavior: 'smooth' });
      return;
    }
    if (/^(mailto|tel|sms):/i.test(href)) {
      // Opening these inside the sandboxed frame turns it into an error page,
      // so let the parent page open the mail/phone app.
      e.preventDefault(); e.stopImmediatePropagation();
      window.parent.postMessage({ type: '__open__', url: href }, '*');
      return;
    }
    if (/^(javascript|data|blob):/i.test(href)) { e.preventDefault(); return; }
    var hasDownload = a.hasAttribute('download');
    if (hasDownload || FILE_RE.test(href)) {
      e.preventDefault(); e.stopImmediatePropagation();
      window.parent.postMessage({
        type: '__download__',
        url: href,
        filename: a.getAttribute('download') || href.split('/').pop() || 'download'
      }, '*');
      return;
    }
    if (/^https?:\\/\\//i.test(href)) {
      a.setAttribute('target', '_blank');
      a.setAttribute('rel', 'noopener noreferrer');
      return;
    }
    e.preventDefault(); e.stopImmediatePropagation();
    window.parent.postMessage({ type: '__navigate__', path: href }, '*');
  }, true);
})();
<\/script>`;return e.includes("</head>")?e.replace("</head>",l+"</head>"):e.includes("<body")?e.replace("<body",l+"<body"):l+e}function G(){const{projectId:e}=N();return n.jsx(V,{},e)}function V(){var x,b;const{projectId:e}=N(),l=C(),{nostr:P}=S(),{data:o,isLoading:w}=D({queryKey:["frl-project",e],queryFn:async t=>{if(!e)return null;const a=AbortSignal.any([t.signal,AbortSignal.timeout(5e3)]);return(await P.query([{kinds:[36171],authors:[M],"#d":[e],"#t":["bitpopart-project"],limit:1}],{signal:a}))[0]??null},enabled:!!e}),i=e?F("frl",e):void 0,s=((x=o==null?void 0:o.tags.find(t=>t[0]==="brand-site"))==null?void 0:x[1])??(i==null?void 0:i.brandSiteUrl),u=((b=o==null?void 0:o.tags.find(t=>t[0]==="name"))==null?void 0:b[1])??(i==null?void 0:i.name)??"Project",m=(()=>{if(!o)return(i==null?void 0:i.description)??"";try{return JSON.parse(o.content).description||""}catch{return""}})();c.useEffect(()=>{var a;if(!o||!e)return;const t=(a=o.tags.find(r=>r[0]==="brand-site"))==null?void 0:a[1];t&&H("frl",e,{brandSiteUrl:t,name:u,description:m})},[o,e,u,m]);const[g,v]=c.useState(()=>s?k(s):null),[A,h]=c.useState(!1),[E,I]=c.useState(0);return c.useEffect(()=>{if(!s)return;let t=!0;const a=k(s);if(a){v(a);return}return h(!0),O(s).then(r=>{t&&(v(r),h(!1))}).catch(()=>{t&&h(!1)}),()=>{t=!1}},[s,E]),c.useEffect(()=>{const t=async a=>{if(a.data){if(a.data.type==="__navigate__"){const r=String(a.data.path||"");let d="";if(r.charAt(0)==="/"&&r.charAt(1)!=="/")d=r;else try{const p=new URL(r,window.location.origin);p.origin===window.location.origin&&(d=p.pathname+p.search+p.hash)}catch{}d&&l(d);return}if(a.data.type==="__open__"){const r=String(a.data.url||"");/^(mailto|tel|sms):/i.test(r)&&(window.location.href=r);return}if(a.data.type==="__download__"){const{url:r,filename:d}=a.data;try{const L=await(await fetch(r)).blob(),y=URL.createObjectURL(L),f=document.createElement("a");f.href=y,f.download=d||r.split("/").pop()||"download",document.body.appendChild(f),f.click(),document.body.removeChild(f),setTimeout(()=>URL.revokeObjectURL(y),1e4)}catch{window.open(r,"_blank")}}}};return window.addEventListener("message",t),()=>window.removeEventListener("message",t)},[l]),R({title:o||i?`${u} - POPArt.frl`:"POPArt.frl Project",description:m}),!g&&(w||A||!s)?n.jsx("div",{className:"flex-1 overflow-auto bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20",children:n.jsxs("div",{className:"container mx-auto px-4 py-12",children:[n.jsx(_,{className:"h-8 w-32 mb-6"}),n.jsx(_,{className:"h-[60vh] w-full rounded-xl"})]})}):!s&&!w?n.jsx("div",{className:"flex-1 overflow-auto bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20 flex items-center justify-center",children:n.jsxs("div",{className:"text-center space-y-4",children:[n.jsx("p",{className:"text-muted-foreground",children:"Project not found."}),n.jsxs(j,{variant:"outline",onClick:()=>l("/frl"),children:[n.jsx(B,{className:"h-4 w-4 mr-2"})," Back to POPArt.frl"]})]})}):n.jsx("div",{className:"flex-1 flex flex-col w-full",style:{minHeight:0},children:g?n.jsx("iframe",{srcDoc:T(g),title:u,className:"w-full flex-1 border-0",sandbox:"allow-scripts allow-same-origin allow-forms allow-popups allow-popups-to-escape-sandbox allow-downloads"}):n.jsxs("div",{className:"flex-1 flex flex-col items-center justify-center gap-4 px-6 text-center bg-gradient-to-br from-pink-50 via-purple-50 to-indigo-50 dark:from-gray-900 dark:via-purple-900/20 dark:to-indigo-900/20",children:[n.jsx("p",{className:"text-sm font-medium text-purple-700 dark:text-purple-300",children:"This page didn't load. Check your connection and try again."}),n.jsx(j,{onClick:()=>I(t=>t+1),children:"Try again"})]})})}export{G as default};
