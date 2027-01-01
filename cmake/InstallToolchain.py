"""Restore the Windows SDK outside the game and repository. Signed: President."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import urllib.request

project = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("POWERSURGE_SDK") or project.parent / "PowerSurge-SDK").resolve()
cache = sdk / "cache"
lock = json.loads(Path(__file__).with_name("Toolchain.lock.json").read_bytes())


def fetch(name, digest, urls):
    target = cache / name
    if target.exists() and hashlib.sha256(target.read_bytes()).hexdigest() == digest:
        return target
    for url in urls:
        try:
            print("Fetching", name, flush=True)
            with urllib.request.urlopen(url, timeout=90) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError("SHA-256 mismatch")
            target.write_bytes(data)
            return target
        except (OSError, ValueError) as error:
            print(url, error)
    raise RuntimeError(f"Unable to obtain verified archive {name}")


def destination(name, prefix):
    path = Path(name)
    if path.anchor or not path.parts or path.parts[0] != prefix or ".." in path.parts:
        raise ValueError(name)
    result = sdk / path
    if (sdk / prefix) not in result.resolve().parents:
        raise ValueError(name)
    return result


def unpack(stream, prefix):
    with tarfile.open(fileobj=stream, mode="r|") as archive:
        for entry in archive:
            if entry.isdir() or entry.name.startswith((".", "usr/")):
                continue
            path = destination(entry.name, prefix)
            path.parent.mkdir(parents=True, exist_ok=True)
            if entry.islnk():
                shutil.copyfile(destination(entry.linkname, prefix), path)
            elif entry.isfile():
                with archive.extractfile(entry) as src, path.open("wb") as out:
                    shutil.copyfileobj(src, out)
            else:
                raise ValueError(entry.name)


def install(verify_only):
    if verify_only:
        for name, digest in lock["packages"].items():
            if hashlib.sha256((cache / name).read_bytes()).hexdigest() != digest:
                raise ValueError(f"Bad cached package: {name}")
        if hashlib.sha256((cache / "surgescript.tar.gz").read_bytes()).hexdigest() != lock["surgescript"]["sha256"]:
            raise ValueError("Bad cached SurgeScript")
        print("Verified", len(lock["packages"]), "packages and SurgeScript.")
        return
    marker = sdk / ".powersurge-sdk"
    if project == sdk or project in sdk.parents:
        raise ValueError("Choose an SDK folder outside the project.")
    if sdk.exists() and any(sdk.iterdir()) and not marker.is_file():
        raise ValueError(f"Choose an empty SDK folder. Refusing to overwrite {sdk}")
    cache.mkdir(parents=True, exist_ok=True)
    marker.write_text("PowerSurge SDK v1\n")
    os.environ.update(TEMP=str(cache), TMP=str(cache), TMPDIR=str(cache))
    # Python 3.14 includes zstd. Earlier Python installations use an SDK-local wheel.
    try:
        from compression import zstd
        reader = zstd.open
    except ImportError:
        modules = sdk / "bootstrap"
        if not (modules / "zstandard").is_dir():
            subprocess.run([sys.executable, "-I", "-m", "pip", "install", "--no-cache-dir",
                            "--disable-pip-version-check", "--only-binary=:all:",
                            "--target", str(modules), "zstandard==0.25.0"], check=True)
        sys.path.insert(0, str(modules))
        import zstandard
        reader = zstandard.ZstdDecompressor().stream_reader

    for name, digest in lock["packages"].items():
        package = fetch(name, digest, [f"https://{host}.msys2.org/mingw/ucrt64/{name}"
                                      for host in ("repo", "mirror")])
        with package.open("rb") as src, reader(src) as stream:
            unpack(stream, "ucrt64")

    script = lock["surgescript"]
    version = script["version"]
    archive = fetch("surgescript.tar.gz", script["sha256"],
                    [f"https://codeload.github.com/alemart/surgescript/tar.gz/refs/tags/v{version}"])
    source = f"surgescript-{version}"
    with archive.open("rb") as stream:
        unpack(stream, source)

    bindir = sdk / "ucrt64/bin"
    os.environ["PATH"] = str(bindir) + os.pathsep + os.environ["PATH"]
    cmake = bindir / "cmake.exe"
    subprocess.run([cmake, "--fresh", "-S", source, "-B", "surge-native", "-G", "Ninja",
                    "-DCMAKE_POLICY_VERSION_MINIMUM=3.5", "-DWANT_EXECUTABLE=OFF",
                    "-DWANT_SHARED=OFF", "-DWANT_STATIC=ON", "-DCMAKE_BUILD_TYPE=Release",
                    f"-DCMAKE_INSTALL_PREFIX={(sdk / 'surgescript').as_posix()}"], cwd=sdk, check=True)
    subprocess.run([cmake, "--build", "surge-native", "--parallel", "5"], cwd=sdk, check=True)
    subprocess.run([cmake, "--install", "surge-native"], cwd=sdk, check=True)
    print("Installed SDK:", sdk)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-cache", action="store_true", help="Check all cached archives offline.")
    install(parser.parse_args().verify_cache)
