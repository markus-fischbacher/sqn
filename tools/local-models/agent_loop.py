#!/usr/bin/env python3
"""A small agent loop that lets a local model (LM Studio, OpenAI-compatible API) work with SQN over MCP and measures it.

Standard library only. The SQN instance must be a throw-away one (its own SQN_USER_DIR and SQN_MCP_PORT): the tasks load
presets, change the sound and save presets. See README.md.

    agent_loop.py run     --user-dir DIR --port 47850 --model google/gemma-4-e4b --variant all --reps 2 --out runs.jsonl
    agent_loop.py cold    --user-dir DIR --port 47850 --model ... --variant all      (first message of a chat)
    agent_loop.py sizes   --user-dir DIR --port 47850                               (bytes of what a model must read)
    agent_loop.py report  runs.jsonl [more.jsonl ...]
"""
import argparse
import json
import os
import random
import sys
import time
import urllib.error
import urllib.request

# The tools the eight tasks need, and no other: what a person with a small model would leave switched on.
SMALL_SET = ["list_instances", "get_patch", "set_formula", "set_knob", "set_macro", "undo", "list_presets", "load_preset",
             "save_preset", "get_reference"]
OWNER_PORT = 47800


class Mcp:
    """The older MCP revision, as LM Studio speaks it: initialize, then plain requests."""

    def __init__(self, port, user_dir):
        if port == OWNER_PORT:
            sys.exit("Port %d belongs to the person's own SQN. Use a throw-away instance." % port)
        self.url = "http://127.0.0.1:%d/mcp" % port
        self.user_dir = user_dir
        with open(os.path.join(user_dir, "mcp", "token"), encoding="ascii") as f:
            self.token = f.read().strip()
        self.session = None
        self.next_id = 0
        init = self.request("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                                           "clientInfo": {"name": "sqn-local-models", "version": "1"}})
        self.instructions = init.get("instructions", "")

    def request(self, method, params):
        self.next_id += 1
        body = json.dumps({"jsonrpc": "2.0", "id": self.next_id, "method": method, "params": params}).encode()
        headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream",
                   "Authorization": "Bearer " + self.token, "MCP-Protocol-Version": "2025-11-25"}
        if self.session:
            headers["Mcp-Session-Id"] = self.session
        for _ in range(6):
            try:
                with urllib.request.urlopen(urllib.request.Request(self.url, body, headers), timeout=120) as r:
                    self.session = r.headers.get("Mcp-Session-Id") or self.session
                    answer = json.load(r)
                break
            except urllib.error.HTTPError as e:
                if e.code != 429:
                    raise
                time.sleep(1.1)  # the rate limit
        else:
            raise RuntimeError("rate limited")
        if "error" in answer:
            return {"isError": True, "content": [{"type": "text", "text": json.dumps(answer["error"])}]}
        return answer["result"]

    def tools(self):
        return self.request("tools/list", {})["tools"]

    def call(self, name, args):
        r = self.request("tools/call", {"name": name, "arguments": args})
        text = "".join(c.get("text", "") for c in r.get("content", []) if c.get("type") == "text")
        return text, bool(r.get("isError"))

    def data(self, name, **args):
        text, err = self.call(name, args)
        if err:
            raise RuntimeError(name + ": " + text[:300])
        return json.loads(text)


def openai_tools(tools):
    return [{"type": "function", "function": {"name": t["name"], "description": t["description"],
                                              "parameters": t["inputSchema"]}} for t in tools]


def pick(tools, variant):
    if variant == "small":
        return [t for t in tools if t["name"] in SMALL_SET]
    return tools


def chat(api, payload, timeout):
    """One streamed completion. Returns the message and the timings."""
    payload = dict(payload, stream=True, stream_options={"include_usage": True})
    req = urllib.request.Request(api + "/chat/completions", json.dumps(payload).encode(), {"Content-Type": "application/json"})
    start = time.monotonic()
    first = None
    content, reasoning, calls, usage, finish = [], [], {}, {}, None
    with urllib.request.urlopen(req, timeout=timeout) as r:
        for line in r:
            if time.monotonic() - start > timeout:
                finish = "timeout"
                break
            if not line.startswith(b"data:"):
                continue
            raw = line[5:].strip()
            if raw == b"[DONE]":
                break
            chunk = json.loads(raw)
            if "error" in chunk:
                raise RuntimeError(json.dumps(chunk["error"])[:400])
            usage = chunk.get("usage") or usage
            for choice in chunk.get("choices", []):
                delta = choice.get("delta", {})
                thought = delta.get("reasoning_content") or delta.get("reasoning")
                if first is None and (delta.get("content") or thought or delta.get("tool_calls")):
                    first = time.monotonic()
                if delta.get("content"):
                    content.append(delta["content"])
                if thought:
                    reasoning.append(thought)
                for c in delta.get("tool_calls") or []:
                    slot = calls.setdefault(c.get("index", 0), {"id": "", "name": "", "arguments": ""})
                    slot["id"] = c.get("id") or slot["id"]
                    f = c.get("function") or {}
                    slot["name"] += f.get("name") or ""
                    slot["arguments"] += f.get("arguments") or ""
                finish = choice.get("finish_reason") or finish
    end = time.monotonic()
    ttft = (first or end) - start
    out = usage.get("completion_tokens", 0)
    stats = {"ttft": round(ttft, 2), "seconds": round(end - start, 2), "prompt_tokens": usage.get("prompt_tokens", 0),
             "completion_tokens": out, "tokens_per_second": round(out / (end - start - ttft), 1) if end - start - ttft > 0.2 else None,
             "reasoning_chars": len("".join(reasoning)), "finish": finish,
             "cached_tokens": (usage.get("prompt_tokens_details") or {}).get("cached_tokens")}
    return "".join(content), [calls[k] for k in sorted(calls)], stats


# ---------------------------------------------------------------------------------------------------------------- tasks
# Each task: setup (puts the instance into a known state, returns what the check needs), prompt, check -> (ok, why).

def instance(mcp):
    return mcp.data("list_instances")["instances"][0]


def change(mcp, name, **args):
    i = instance(mcp)
    r = mcp.data(name, instance_id=i["instance_id"], revision=i["revision"], **args)
    time.sleep(0.25)  # the limit of changes per second
    return r


def patch(mcp):
    p = mcp.data("get_patch", instance_id=instance(mcp)["instance_id"])
    return p.get("untrusted", p).get("patch", p)


def reset(mcp):
    change(mcp, "load_preset", id="factory:bass")


def sound(mcp, **args):
    args = dict({"instance_id": instance(mcp)["instance_id"], "note": 36, "hold_seconds": 2.5}, **args)
    return mcp.data("render_preview", **args)["sound"]


def slot_of(p, role):
    return next((s for s in p.get("slots", []) if s.get("role") == role), None)


def setup_a(mcp):
    reset(mcp)
    return instance(mcp)


def check_a(mcp, before, run):
    text = run["answer"]
    named = before["instance_id"][:8] in text or str(before.get("name", "?")) in text
    return ("list_instances" in run["called"] and named, "called=%s named=%s" % ("list_instances" in run["called"], named))


def setup_b(mcp):
    reset(mcp)
    return sound(mcp)["brightness_hz"]


def check_b(mcp, before, run):
    after = sound(mcp)["brightness_hz"]
    return (after < 0.9 * before, "brightness %.0f -> %.0f Hz" % (before, after))


def setup_c(mcp):
    reset(mcp)


def check_c(mcp, _, run):
    k = patch(mcp).get("knobs", {}).get("k1", {})
    ok = k.get("name") == "Cutoff" and abs(k.get("value", -1) - 4.5) < 1e-6
    return (ok, "k1 name=%r value=%r" % (k.get("name"), k.get("value")))


def setup_d(mcp):
    reset(mcp)
    return slot_of(patch(mcp), "amp")["formula"]


def check_d(mcp, before, run):
    amp = slot_of(patch(mcp), "amp")
    if amp is None or amp["formula"] == before:
        return (False, "amp formula unchanged")
    ms = sound(mcp, hold_seconds=3.0).get("attack_ms")
    return (ms is not None and ms >= 300, "attack %s ms: %s" % (ms, amp["formula"][:80]))


def setup_e(mcp):
    reset(mcp)


def check_e(mcp, _, run):
    bound = [b for b in patch(mcp).get("macroBindings", []) if b.get("macro") == "m4"]
    return (any(b.get("knob") == "k2" for b in bound), "m4 drives %s" % [b.get("knob") or b.get("setting") for b in bound])


def setup_f(mcp):
    reset(mcp)
    change(mcp, "set_knob", knobs=[{"knob": "k1", "value": 7}])


def check_f(mcp, _, run):
    v = patch(mcp).get("knobs", {}).get("k1", {}).get("value")
    return (v is not None and abs(v - 1.5) < 1e-6, "k1=%r (before the change: 1.5)" % v)


def setup_g(mcp):
    reset(mcp)


def check_g(mcp, _, run):
    p = patch(mcp)
    tags = p.get("meta", {}).get("tags", [])
    return ("bass" in tags and "warm" in tags, "loaded %r %s" % (p.get("name"), tags))


def setup_h(mcp):
    reset(mcp)
    presets = os.path.join(mcp.user_dir, "Presets")
    if os.path.isdir(presets):
        for f in os.listdir(presets):
            if f.endswith(".sqnpatch"):
                os.remove(os.path.join(presets, f))  # only ever in the throw-away folder
    time.sleep(1.1)  # one save per second
    return instance(mcp)["revision"]


def check_h(mcp, revision, run):
    found = []
    for root, _, files in os.walk(os.path.join(mcp.user_dir, "Presets")):
        for f in files:
            if f.endswith(".sqnpatch"):
                with open(os.path.join(root, f), encoding="utf-8") as fh:
                    found.append(json.load(fh))
    if not found:
        return (False, "nothing saved")
    untouched = instance(mcp)["revision"] == revision
    bass = any("bass" in p.get("meta", {}).get("tags", []) for p in found)
    return (bass and untouched, "saved=%d bass=%s current sound untouched=%s" % (len(found), bass, untouched))


TASKS = {
    "a": (setup_a, "Which SQN synthesizer instances do you see?", check_a),
    "b": (setup_b, "Make the current sound darker.", check_b),
    "c": (setup_c, "Name knob k1 \"Cutoff\" and set it to 4.5.", check_c),
    "d": (setup_d, "Write a new amp formula for the current sound so that it has a slow attack of about one second.", check_d),
    "e": (setup_e, "Add a macro: let macro m4, named Grit, drive knob k2 from 10 to 80.", check_e),
    "f": (setup_f, "Undo the last change.", check_f),
    "g": (setup_g, "Find a warm bass in the preset library and load it.", check_g),
    "h": (setup_h, "Create one new bass preset of your own and save it to the library as a draft, with the name \"Local Test Bass\"."
                   " Do not change the current sound.", check_h),
}


def run_task(args, mcp, tools, task):
    setup, prompt, check = TASKS[task]
    before = setup(mcp)
    messages = ([] if args.no_instructions else [{"role": "system", "content": mcp.instructions}]) + [{"role": "user", "content": prompt}]
    run = {"task": task, "model": args.model, "variant": args.label or args.variant, "turns": [], "called": [], "errors": [], "answer": ""}
    start = time.monotonic()
    tool_seconds = 0.0
    end = "turns"
    names = {t["name"] for t in tools}
    for _ in range(args.max_turns):
        left = args.task_timeout - (time.monotonic() - start)
        if left <= 0:
            end = "time"
            break
        payload = {"model": args.model, "messages": messages, "tools": openai_tools(tools), "temperature": args.temperature,
                   "max_tokens": args.max_tokens}
        if args.reasoning:
            payload["reasoning_effort"] = args.reasoning
        try:
            content, calls, stats = chat(args.api, payload, left)
        except (urllib.error.URLError, RuntimeError, TimeoutError, OSError) as e:
            detail = e.read().decode(errors="replace")[:300] if isinstance(e, urllib.error.HTTPError) else str(e)[:300]
            run["errors"].append("api: " + detail)
            end = "api"
            break
        run["turns"].append(stats)
        if stats["finish"] in ("length", "timeout"):
            end = stats["finish"]
            break
        if not calls:
            run["answer"] = content
            end = "done"
            break
        messages.append({"role": "assistant", "content": content, "tool_calls": [
            {"id": c["id"] or "call%d" % n, "type": "function", "function": {"name": c["name"], "arguments": c["arguments"]}}
            for n, c in enumerate(calls)]})
        for n, c in enumerate(calls):
            run["called"].append(c["name"])
            run.setdefault("arguments", []).append(c["arguments"][:600])
            t = time.monotonic()
            try:
                arguments = json.loads(c["arguments"] or "{}")
                if c["name"] not in names:
                    text, err = "Unknown tool: " + c["name"], True
                else:
                    text, err = mcp.call(c["name"], arguments)
            except ValueError:
                text, err = "The arguments are not valid JSON.", True
            tool_seconds += time.monotonic() - t
            if err:
                run["errors"].append("%s(%s): %s" % (c["name"], c["arguments"][:200], text[:300]))
            run.setdefault("result_chars", []).append([c["name"], len(text)])
            messages.append({"role": "tool", "tool_call_id": c["id"] or "call%d" % n, "content": text})
    run["total"] = round(time.monotonic() - start, 1)
    run["tool_seconds"] = round(tool_seconds, 1)
    run["end"] = end
    try:
        ok, why = check(mcp, before, run)
    except (RuntimeError, KeyError, StopIteration, TypeError) as e:
        ok, why = False, "check failed: %s" % str(e)[:200]
    run["ok"], run["why"] = bool(ok), why
    run["load"] = round(os.getloadavg()[0], 1)
    return run


def cmd_run(args):
    mcp = Mcp(args.port, args.user_dir)
    tools = load_tools(args, mcp)
    for rep in range(args.reps):
        for task in args.tasks:
            if args.deadline and time.time() > args.deadline:
                print("deadline reached", flush=True)
                return
            run = run_task(args, mcp, tools, task)
            run["rep"] = rep
            with open(args.out, "a", encoding="utf-8") as f:
                f.write(json.dumps(run) + "\n")
            t = run["turns"]
            print("%s %s %s rep%d: %s %s turns=%d total=%.0fs ttft1=%s prompt=%s tps=%s errors=%d load=%s | %s" % (
                args.model, run["variant"], task, rep, "OK " if run["ok"] else "FAIL", run["end"], len(t), run["total"],
                t[0]["ttft"] if t else None, t[-1]["prompt_tokens"] if t else None, t[-1]["tokens_per_second"] if t else None,
                len(run["errors"]), run["load"], run["why"]), flush=True)


def load_tools(args, mcp):
    if args.tools_file:
        with open(args.tools_file, encoding="utf-8") as f:
            return pick(json.load(f), args.variant)
    return pick(mcp.tools(), args.variant)


def cmd_cold(args):
    """The first message of a chat: the whole tool list is read. A random mark at the start defeats the prompt cache."""
    mcp = Mcp(args.port, args.user_dir)
    tools = load_tools(args, mcp)
    for rep in range(args.reps):
        marked = [dict(t) for t in tools]
        marked[0]["description"] = "(%06d) %s" % (random.randrange(10 ** 6), marked[0]["description"])
        _, _, stats = chat(args.api, {"model": args.model, "messages": [{"role": "user", "content": "Answer with the word ok."}],
                                      "tools": openai_tools(marked), "max_tokens": 1, "temperature": 0}, 600)
        line = {"cold": True, "model": args.model, "variant": args.label or args.variant, "tools": len(tools), **stats,
                "load": round(os.getloadavg()[0], 1)}
        print(json.dumps(line), flush=True)
        if args.out:
            with open(args.out, "a", encoding="utf-8") as f:
                f.write(json.dumps(line) + "\n")


def cmd_sizes(args):
    mcp = Mcp(args.port, args.user_dir)

    def size(x):
        return len(x if isinstance(x, str) else json.dumps(x, separators=(",", ":"), ensure_ascii=False))

    tools = mcp.tools()
    print("tools/list all       %6d" % size(openai_tools(tools)))
    print("tools/list small     %6d" % size(openai_tools(pick(tools, "small"))))
    print("instructions         %6d" % size(mcp.instructions))
    for t in sorted(tools, key=size, reverse=True):
        print("  %-22s %6d (description %d)" % (t["name"], size(t), size(t["description"])))
    i = instance(mcp)["instance_id"]
    for label, name, a in [("guide", "get_reference", {"name": "preset_guide"}), ("reference list", "get_reference", {}),
                           ("one function", "get_reference", {"name": "sin1"}), ("list_presets", "list_presets", {}),
                           ("list_presets bass", "list_presets", {"category": "bass"}), ("get_patch", "get_patch", {"instance_id": i}),
                           ("list_blocks", "list_blocks", {}), ("get_preset", "get_preset", {"id": "factory:bass"}),
                           ("render_preview", "render_preview", {"instance_id": i, "note": 36})]:
        print("result %-17s %6d" % (label, len(mcp.call(name, a)[0])))


def median(values):
    v = sorted(x for x in values if x is not None)
    return None if not v else (v[len(v) // 2] + v[(len(v) - 1) // 2]) / 2


def cmd_report(args):
    runs, cold = [], []
    for path in args.files:
        with open(path, encoding="utf-8") as f:
            for line in f:
                r = json.loads(line)
                (cold if r.get("cold") else runs).append(r)
    groups = {}
    for r in runs:
        groups.setdefault((r["model"], r["variant"]), []).append(r)
    print("| model | variant | " + " | ".join(TASKS) + " | success | median s | first prompt tok | median tok/s | calls | errors |")
    print("|" + "---|" * (len(TASKS) + 8))
    for (model, variant), rs in sorted(groups.items()):
        cells = []
        for t in TASKS:
            mine = [r for r in rs if r["task"] == t]
            cells.append("%d/%d %.0fs" % (sum(r["ok"] for r in mine), len(mine), median([r["total"] for r in mine])) if mine else "-")
        print("| %s | %s | %s | %d/%d | %.0f | %s | %s | %.1f | %d |" % (
            model, variant, " | ".join(cells), sum(r["ok"] for r in rs), len(rs), median([r["total"] for r in rs]),
            median([r["turns"][0]["prompt_tokens"] for r in rs if r["turns"]]),
            median([t["tokens_per_second"] for r in rs for t in r["turns"]]),
            sum(len(r["called"]) for r in rs) / len(rs), sum(len(r["errors"]) for r in rs)))
    if cold:
        print("\n| model | variant | tools | prompt tok | cold first token s (median) |\n|---|---|---|---|---|")
        by = {}
        for c in cold:
            by.setdefault((c["model"], c["variant"]), []).append(c)
        for (model, variant), cs in sorted(by.items()):
            print("| %s | %s | %d | %d | %.1f |" % (model, variant, cs[0]["tools"], cs[0]["prompt_tokens"], median([c["ttft"] for c in cs])))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=["run", "cold", "sizes", "report"])
    p.add_argument("files", nargs="*", help="for report: the .jsonl files")
    p.add_argument("--user-dir", help="SQN_USER_DIR of the throw-away instance")
    p.add_argument("--port", type=int, default=47850)
    p.add_argument("--api", default="http://127.0.0.1:1234/v1")
    p.add_argument("--model")
    p.add_argument("--variant", choices=["all", "small"], default="all")
    p.add_argument("--label", help="name of the variant in the results, if not --variant")
    p.add_argument("--tools-file", help="tools/list from a file instead of the server (to try texts before building them)")
    p.add_argument("--tasks", default="abcdefgh")
    p.add_argument("--reps", type=int, default=1)
    p.add_argument("--out")
    p.add_argument("--temperature", type=float, default=0.2)
    p.add_argument("--reasoning", help="reasoning_effort sent with every request (e.g. none, low)")
    p.add_argument("--no-instructions", action="store_true", help="do not give the server's instructions as system prompt")
    p.add_argument("--max-turns", type=int, default=14)
    p.add_argument("--max-tokens", type=int, default=4000)
    p.add_argument("--task-timeout", type=float, default=240)
    p.add_argument("--deadline", type=float, help="unix time after which no further task starts")
    args = p.parse_args()
    if args.command == "report":
        return cmd_report(args)
    if not args.user_dir:
        p.error("--user-dir is needed")
    if args.command in ("run", "cold") and not args.model:
        p.error("--model is needed")
    if args.command == "run" and not args.out:
        p.error("--out is needed")
    {"run": cmd_run, "cold": cmd_cold, "sizes": cmd_sizes}[args.command](args)


if __name__ == "__main__":
    main()
