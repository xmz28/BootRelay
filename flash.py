"""Run a trusted local flash command after the target enters download mode."""
import argparse
import subprocess
import sys
from pathlib import Path


def run(device, command):
    client = str(Path(__file__).with_name("bootrelay.py"))
    def send(action):
        subprocess.run([sys.executable, client, action, device], check=True, timeout=20)
    send("enter")
    # The board-specific tool must wait for its target and verify the write.
    subprocess.run(command, check=True)
    send("reset")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device")
    parser.add_argument("command", nargs="+")
    args = parser.parse_args()
    run(args.device, args.command)
