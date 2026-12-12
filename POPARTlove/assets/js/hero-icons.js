// Home page header: the love icons show one by one, fading from one to the next.
(function () {
  var box = document.querySelector(".icon-carousel[data-icons]");
  if (!box) return;
  var pics = Array.prototype.slice.call(box.querySelectorAll("img"));
  if (pics.length < 2) return;
  var dots = document.createElement("div");
  dots.className = "icon-dots";
  var cur = 0, timer = null;
  function show(n) {
    cur = (n + pics.length) % pics.length;
    pics.forEach(function (p, i) { p.classList.toggle("on", i === cur); });
    Array.prototype.forEach.call(dots.children, function (d, i) { d.setAttribute("aria-current", i === cur ? "true" : "false"); });
  }
  pics.forEach(function (p, i) {
    var b = document.createElement("button");
    b.type = "button"; b.setAttribute("aria-label", "Show icon " + (i + 1));
    b.addEventListener("click", function () { show(i); start(); });
    dots.appendChild(b);
  });
  box.parentNode.insertBefore(dots, box.nextSibling);
  function start() {
    clearInterval(timer);
    if (window.matchMedia && matchMedia("(prefers-reduced-motion: reduce)").matches) return;
    timer = setInterval(function () { if (!document.hidden) show(cur + 1); }, 2800);
  }
  show(0); start();
})();
