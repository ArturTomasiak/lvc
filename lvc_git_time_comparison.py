"""This assumes LVC was built with CONFIRM_VERSION_INPUT = false"""
"""WARNING: THIS TEST DELETES .git AND .lvc"""
import os
import sys
import random
import shutil
import subprocess
from pathlib import Path
from time import perf_counter
from tempfile import NamedTemporaryFile

def prefix_hello_world(paths):
    for path in paths:
        original = path.read_bytes()
        path.write_bytes(b"Hello world\n" + original)

def apply_changes(paths):
    prefix_count = len(paths) // 2

    prefix_hello_world(paths[:prefix_count])

    for path in paths[prefix_count:]:
        path.unlink()

    for _ in range(prefix_count):
        with NamedTemporaryFile(dir=".", prefix="bench-", delete=False) as new_file:
            new_file.write(os.urandom(random.randint(1, 4096)))

def pick_random_files(count, directory="."):
    files = []
    for root, dirs, names in os.walk(directory):
        for name in names:
            path = Path(root) / name
            if not path.is_symlink() and path.is_file():
                files.append(path)

    return random.sample(files, min(count, len(files)))

def remove_if_present(path):
    try:
        shutil.rmtree(path)
    except FileNotFoundError:
        pass

count = int(sys.argv[1]) if len(sys.argv) > 1 else 100
quiet = {"stdout": subprocess.DEVNULL, "stderr": subprocess.DEVNULL}

remove_if_present(".git")
remove_if_present(".lvc")
Path(".gitignore").unlink(missing_ok=True)

files = pick_random_files(count * 2)
if len(files) % 2:
    files.pop()

count = len(files) // 2

subprocess.run(["git", "init"], check=True, **quiet)

start = perf_counter()
subprocess.run(["git", "add", "."], check=True, **quiet)
subprocess.run(["git", "commit", "-m", "time measure test"], check=True, **quiet)
git_cold = (perf_counter() - start) * 1000

apply_changes(files)

start = perf_counter()
subprocess.run(["git", "add", "."], check=True, **quiet)
subprocess.run(["git", "commit", "-m", "time measure test"], check=True, **quiet)
git_20 = (perf_counter() - start) * 1000

subprocess.run(["git", "reset", "--hard", "HEAD~1"], check=True, **quiet)
shutil.rmtree(".git")

subprocess.run(["lvc", "create"], input="L\n\nbenchmark\nmain\n", text=True, check=True, **quiet)

start = perf_counter()
subprocess.run(["lvc", "version", "desc", "time measure test", "*"], check=True, **quiet)
lvc_cold = (perf_counter() - start) * 1000

first_id = subprocess.check_output(
    ["lvc", "history"], text=True
).split()[0]

print("first commit (cold repository)")
print(f"git: {git_cold:.1f} ms")
print(f"lvc: {lvc_cold:.1f} ms")

apply_changes(files)

start = perf_counter()
subprocess.run(["lvc", "version", "desc", "time measure test", "*"], check=True, **quiet)
lvc_20 = (perf_counter() - start) * 1000

print(f"second commit ({count} changed, {count} new, {count} deleted))")
print(f"git: {git_20:.1f} ms")
print(f"lvc: {lvc_20:.1f} ms")

subprocess.run(["lvc", "revert", first_id, "*"], check=True, **quiet)