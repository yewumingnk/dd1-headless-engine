"""One public action in a disposable campaign. No policy or training."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ENTRY = Path(__file__).resolve().parents[1] / "Runtime" / "launch.py"


def run():
    with tempfile.TemporaryDirectory(prefix="dd1-example-") as folder:
        cmd = [sys.executable, "-I", "-S", "-B", "-X", "utf8",
               str(ENTRY), "--state-dir", folder]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              text=True, encoding="utf-8") as proc:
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

            print("Rule core:", request(op="status")["version"])
            slot = "教学示例"
            frame = request(op="new", slot=slot)
            action = frame["actions"][0]  # smoke test only
            after = request(session=frame["session"], revision=frame["revision"],
                            action=action)
            print("Action:", action, "revision:", frame["revision"], "->", after["revision"])
            request(op="close")
            restored = request(op="resume", slot=slot)
            if (restored["revision"], restored["actions"]) != (after["revision"], after["actions"]):
                raise RuntimeError("Resume mismatch")
            print("Resume OK. Available actions:", len(restored["actions"]))
            request(op="close")


if __name__ == "__main__":
    run()
