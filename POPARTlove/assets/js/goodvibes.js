(function () {
  var V = {
    Love: ["Tell someone today that you like having them around.", "Love is loud. Say it out loud.", "Be the reason somebody smiles at their phone.", "Big hearts, bright colours, no small talk.", "Send that thank you message you keep thinking about.", "Draw a heart on something that does not expect it."],
    Freedom: ["Take the long way home and look up.", "Wear the bright colour. Nobody is the boss of your outfit.", "Make something just for the fun of it.", "You do not need permission to start.", "Say no to one thing and yes to one thing today.", "Turn the music up and walk like it is your street."],
    Joy: ["Good vibes first.", "Today is a good day to be a little silly.", "Dance in the kitchen. Dishes can wait.", "Find one thing that is yellow and smile at it.", "Share your snack. Double the joy.", "Laugh at something small, on purpose."]
  };
  var colors = { Love: "pink", Freedom: "sky", Joy: "yellow" };
  var tribe = "all", last = "", cur = null;
  var $ = function (i) { return document.getElementById(i); };
  function pick() {
    var names = tribe === "all" ? Object.keys(V) : [tribe];
    var t = names[Math.floor(Math.random() * names.length)], list = V[t], i, tries = 0;
    do { i = Math.floor(Math.random() * list.length); tries++; } while (list[i] === last && tries < 8);
    last = list[i]; cur = { tribe: t, text: list[i] };
    $("gv-tribe").textContent = t; $("gv-text").textContent = list[i];
    var card = $("gv-card"); card.className = "panel " + colors[t];
  }
  $("gv-new").addEventListener("click", pick);
  $("gv-copy").addEventListener("click", function () {
    var m = $("gv-msg"), txt = cur ? cur.text + " (" + cur.tribe + ") https://popart.love/goodvibes/" : "";
    if (!txt) { m.textContent = "Tap New vibe first."; return; }
    var done = function () { m.textContent = "Copied. Send it to someone."; };
    if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(txt).then(done, function () { m.textContent = txt; });
    else m.textContent = txt;
  });
  $("gv-tribes").addEventListener("click", function (e) {
    var b = e.target.closest("button[data-t]"); if (!b) return;
    tribe = b.getAttribute("data-t");
    Array.prototype.forEach.call(this.querySelectorAll("button"), function (x) { x.setAttribute("aria-pressed", x === b ? "true" : "false"); });
    pick();
  });
  pick();
})();
