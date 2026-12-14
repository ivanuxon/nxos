import json
import os
import subprocess
import sys

def load_project(path="ide/nap.project.json"):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)

def build_and_pack(proj):
    os.makedirs("build", exist_ok=True)
    bin_path = f"build/{proj['name']}.bin"
    nap_path = proj["output_nap"]

    # 1. Компиляция утилиты (подправь флаги под свой target/freestanding при необходимости)
    cmd_cc = ["gcc", "-ffreestanding", "-O2", proj["source"], "-o", bin_path]
    print("[IDE] Compiling:", " ".join(cmd_cc))
    subprocess.run(cmd_cc, check=True)

    # 2. Сборка mk_nap при отсутствии
    mk_nap_bin = "tools/mk_nap"
    if not os.path.exists(mk_nap_bin):
        subprocess.run(["gcc", "-O2", "tools/mk_nap.c", "-I.", "-o", mk_nap_bin], check=True)

    # 3. Упаковка в .nap
    cmd_pack = [mk_nap_bin, proj["name"], bin_path, nap_path]
    print("[IDE] Packing:", " ".join(cmd_pack))
    subprocess.run(cmd_pack, check=True)

def publish_github(proj, message=None):
    gh = proj["github"]
    pkg_dir = gh["packages_dir"]
    os.makedirs(pkg_dir, exist_ok=True)

    nap_src = proj["output_nap"]
    nap_dst = os.path.join(pkg_dir, os.path.basename(nap_src))
    with open(nap_src, "rb") as src, open(nap_dst, "wb") as dst:
        dst.write(src.read())

    msg = message or f"napi: release {proj['name']} v{proj['version']}"
    subprocess.run(["git", "add", nap_dst], check=True)
    subprocess.run(["git", "commit", "-m", msg], check=False)
    subprocess.run(["git", "push", gh["remote"], gh["branch"]], check=True)
    print(f"[IDE] Published {nap_dst} -> {gh['remote']}/{gh['branch']}")

def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "build"
    proj = load_project()

    if cmd == "build":
        build_and_pack(proj)
    elif cmd == "publish":
        build_and_pack(proj)
        publish_github(proj, sys.argv[2] if len(sys.argv) > 2 else None)
    else:
        print("Usage: python3 ide/nap_ide.py [build|publish] [commit_msg]")

if __name__ == "__main__":
    main()
