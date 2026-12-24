"""Runs a .bat with the very command line the app makes for it (outfit_manager.script_command), with a few Enters and then
nothing on its input.   python run_update.py <path of the .bat> [arguments]"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "app"))
from outfit_manager import script_command  # noqa: E402

p = subprocess.run(script_command(Path(sys.argv[1]), *sys.argv[2:]), cwd=str(Path(sys.argv[1]).parent), input=b"\r\n\r\n\r\n",
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=240)
sys.stdout.buffer.write(p.stdout)
