"""Collect a short rc89 tutorial trajectory. Python 3.13, standard library only."""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

# Deliberately limited to public features used by this tutorial.
FEATURES = ("phase", "mode", "week", "zone", "torch", "round", "actor",
            "team", "enemies", "skills", "battles", "ending")


def observation(frame):
    obs = {key: frame[key] for key in FEATURES if key in frame}
    obs["position"] = (frame.get("map") or {}).get("position")
    return obs


def choose(obs, actions, visited):
    """Replace this function with a policy that returns a zero-based index."""
    if obs["phase"] == "combat":
        return next((i for i, a in enumerate(actions) if a[0] == "skill"), 0)
    for i, a in enumerate(actions):
        if a[0] == "battle":
            return i
    for i, a in enumerate(actions):
        if a[0] == "move" and a[1] not in visited:
            return i
    return None  # Outside the scope of the tutorial policy.


def collect(proc, limit):
    def request(**fields):
        proc.stdin.write(json.dumps(fields, ensure_ascii=False) + "\n")
        proc.stdin.flush()
        line = proc.stdout.readline()
        if not line:
            raise RuntimeError("Engine closed its output")
        response = json.loads(line)
        if "error" in response:
            raise RuntimeError(response["error"])
        return response

    frame = request(op="new", slot="采样示例")
    visited = set()
    rows = []
    for step in range(limit):
        obs = observation(frame)
        actions = frame["actions"]
        if not actions:
            break
        visited.add(obs["position"])
        index = choose(obs, actions, visited)
        if index is None:
            break
        if type(index) is not int or not 0 <= index < len(actions):
            raise ValueError("Invalid policy index")
        after = request(session=frame["session"], revision=frame["revision"],
                        action=actions[index])
        terminal = after["phase"] == "ending"
        rows.append(dict(step=step, obs=obs, actions=actions, index=index,
                         action=actions[index], next_obs=observation(after),
                         next_actions=after["actions"], terminated=terminal,
                         truncated=False))
        print(step, obs["phase"], actions[index][0], "->", after["phase"])
        frame = after
        if terminal:
            break
    request(op="close")
    if not rows:
        raise RuntimeError("No supported tutorial actions")
    rows[-1]["truncated"] = not rows[-1]["terminated"]
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, default=Path(__file__).resolve().parents[1] / "Runtime")
    parser.add_argument("--steps", type=int, default=6)
    parser.add_argument("--out", type=Path, default=Path("tutorial.jsonl"))
    args = parser.parse_args()
    entry = args.runtime.resolve() / "launch.py"
    if not entry.is_file():
        parser.error("--runtime must point to the directory containing launch.py")
    if args.steps < 1:
        parser.error("--steps must be positive")
    if args.out.exists():
        parser.error("output exists; choose a different --out filename")
    with tempfile.TemporaryDirectory(prefix="dd1-sample-") as state:
        cmd = [sys.executable, "-I", "-S", "-B", "-X", "utf8",
               str(entry), "--state-dir", state]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              text=True, encoding="utf-8") as proc:
            rows = collect(proc, args.steps)
    with args.out.open("x", encoding="utf-8") as out:
        for row in rows:
            print(json.dumps(row, ensure_ascii=False), file=out)
    print(f"{len(rows)} transitions -> {args.out}")


if __name__ == "__main__":
    main()
