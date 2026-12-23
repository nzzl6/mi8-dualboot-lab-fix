"""Interactive read-only Mi 8 xnuloader diagnostics over USB fastboot."""
import argparse
import cmd
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / "local/tools/platform-tools_r34.0.5-windows/fastboot.exe"

class Console(cmd.Cmd):
    prompt = "mi8-usb> "
    def __init__(self, binary):
        super().__init__()
        self.binary = binary

    def emptyline(self):
        pass

    def onecmd(self, line):
        try:
            return super().onecmd(line)
        except (OSError, subprocess.SubprocessError, ValueError) as exc:
            print("USB:", exc)
            if not self.use_rawinput:
                raise

    def fb(self, *args):
        p = subprocess.run([self.binary, "-s", "xnuloader", *args], timeout=15,
                           capture_output=True, text=True, errors="replace", check=True)
        return p.stdout + p.stderr

    def snapshot(self):
        base = ROOT / "local/runs"
        base.mkdir(exist_ok=True, parents=True)
        with tempfile.TemporaryDirectory(dir=base) as d:
            path = Path(d) / "snapshot.log"
            self.fb("oem", "log")
            self.fb("get_staged", str(path))
            return path.read_bytes()

    def show(self, pattern, n=20):
        data = self.snapshot()
        lines = [s for s in data.decode(errors="replace").splitlines() if pattern.search(s)]
        print(f"{len(data)} bytes, {len(lines)} matches")
        for s in lines[-n:]:
            print("".join(c for c in s if c.isprintable())[:512])

    def do_status(self, arg):
        """Show loader state."""
        print(self.fb("getvar", "result").strip())

    def do_ps(self, arg):
        """Last sampled GNSS and system processes (5 s interval, first hour)."""
        self.show(re.compile("usb-ps"), 1)

    def do_gps(self, arg):
        """Recent GNSS events."""
        self.show(re.compile("mi8gnss-|mi8-gnss:|ESW:READY|gpspipe"), 35)

    def do_sky(self, arg):
        """Satellite visibility, signal and fix status without coordinates."""
        self.show(re.compile("mi8-sky:|mi8-gnss: matched fix|mi8-gnss: CoreLocation"), 16)

    def do_location(self, arg):
        """Location service switch and callbacks."""
        self.show(re.compile("mi8-gnss:|mi8-net:|mi8-network-observer:|didUpdateLocations|BigSwitch"), 20)

    def do_grep(self, arg):
        """grep TEXT -- search current log literally."""
        if arg:
            self.show(re.compile(re.escape(arg), re.I))

    def do_tail(self, arg):
        """tail [N] -- last 1 to 200 lines."""
        self.show(re.compile("."), max(1, min(200, int(arg or 20))))

    def do_save(self, arg):
        """Save the current log in local/runs without overwriting files."""
        data = self.snapshot()
        with tempfile.NamedTemporaryFile(dir=ROOT/"local/runs", prefix="usb-", suffix=".log", delete=False) as f:
            f.write(data)
            print(f.name, len(data))

    def do_exit(self, arg):
        """Leave the console without stopping the phone."""
        return True
    do_EOF = do_exit

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fastboot", default=str(DEFAULT))
    p.add_argument("-c", "--command", action="append")
    opts = p.parse_args()
    console = Console(opts.fastboot)
    if opts.command:
        console.use_rawinput = False
        for command in opts.command:
            if console.onecmd(command):
                break
    else:
        console.cmdloop("USB diagnostics. Type help for commands.")
