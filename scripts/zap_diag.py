import asyncio, json, time, urllib.request
import websockets
PK = "43baaf0c28e6cfb195b17ee083e19eb3a4afdfac54d9b6baf170270ed193e34c"
out = []
try:
    lp = json.load(urllib.request.urlopen("https://walletofsatoshi.com/.well-known/lnurlp/bitpopart", timeout=15))
    out.append("lnurlp allowsNostr=%s nostrPubkey=%s" % (lp.get("allowsNostr"), lp.get("nostrPubkey")))
except Exception as e:
    out.append("lnurlp error %s" % e)
async def q(relay):
    try:
        async with websockets.connect(relay, open_timeout=10) as w:
            await w.send(json.dumps(["REQ", "x", {"kinds": [9735], "#p": [PK], "since": int(time.time()) - 6 * 3600}]))
            while True:
                m = json.loads(await asyncio.wait_for(w.recv(), 10))
                if m[0] == "EOSE":
                    break
                if m[0] == "EVENT":
                    ev = m[2]
                    tags = {t[0]: t[1] for t in ev["tags"] if len(t) > 1}
                    desc = json.loads(tags.get("description", "{}") or "{}")
                    out.append("%s receipt at %s signer=%s bolt11=%s... p=%s zapreq_from=%s content=%r" % (
                        relay, time.strftime("%H:%M:%S", time.gmtime(ev["created_at"])), ev["pubkey"][:16],
                        tags.get("bolt11", "")[:24], tags.get("p", "")[:16], desc.get("pubkey", "")[:16], desc.get("content")))
            out.append("%s done" % relay)
    except Exception as e:
        out.append("%s error %r" % (relay, e))
async def main():
    for r in ["wss://relay.damus.io", "wss://nos.lol", "wss://relay.primal.net"]:
        await q(r)
asyncio.run(main())
open("docs/zap-diag.txt", "w").write("\n".join(out) + "\n")
print("\n".join(out))
