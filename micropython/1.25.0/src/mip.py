"""
MicroPython package installer for Smolix (mip, also exposed as `pip`).

Installs packages from the MicroPython package index (micropython.org/pi/v2),
from explicit HTTP(S) URLs, or from github:/gitlab:/codeberg: repositories.
"""

import binascii
import hashlib
import os
import sys

import requests

_PACKAGE_INDEX = "https://micropython.org/pi/v2"
_CHUNK_SIZE = 128
_VERSION = "0.5.1"

# URL templates for repository-backed packages.
_HOSTS = {
    "codeberg:": "codeberg.org/api/v1/repos/{}/{}/raw/{p}?ref={}",
    "github:": "raw.githubusercontent.com/{}/{}/{}/{p}",
    "gitlab:": "gitlab.com/{}/{}/-/raw/{}/{p}",
}
_ALLOWED_MIP_URL_PREFIXES = ("http://", "https://", "codeberg:", "github:", "gitlab:")


def _ensure_path_exists(path):
    split = path.split("/")
    if not split[0]:
        split.pop(0)
        split[0] = "/" + split[0]
    prefix = ""
    for i in range(len(split) - 1):
        prefix += split[i]
        try:
            os.stat(prefix)
        except OSError:
            os.mkdir(prefix)
        prefix += "/"


def _chunk(src, dest):
    buf = memoryview(bytearray(_CHUNK_SIZE))
    while True:
        n = src.readinto(buf)
        if not n:
            break
        dest(buf if n == _CHUNK_SIZE else buf[:n])


def _check_exists(path, short_hash):
    import binascii
    import hashlib

    try:
        with open(path, "rb") as f:
            hs256 = hashlib.sha256()
            _chunk(f, hs256.update)
            existing_hash = str(binascii.hexlify(hs256.digest())[: len(short_hash)], "utf-8")
            return existing_hash == short_hash
    except Exception:
        return False


def _rewrite_url(url, branch=None):
    for provider in _HOSTS:
        if not url.startswith(provider):
            continue
        url_format = _HOSTS[provider]
        components = url[len(provider) :].split("/")
        return _ALLOWED_MIP_URL_PREFIXES[1] + url_format.format(
            components[0], components[1], branch or "HEAD", p="/".join(components[2:])
        )
    return url


def _download_file(url, dest):
    response = requests.get(url)
    try:
        if response.status_code != 200:
            print("Error", response.status_code, "requesting", url)
            return False
        print("Copying:", dest)
        _ensure_path_exists(dest)
        with open(dest, "wb") as f:
            _chunk(response.raw, f.write)
        return True
    finally:
        response.close()


def _install_json(package_json_url, index, target, version, mpy):
    response = requests.get(_rewrite_url(package_json_url, version))
    try:
        if response.status_code != 200:
            print("Package not found:", package_json_url)
            return False
        package_json = response.json()
    finally:
        response.close()

    for target_path, short_hash in package_json.get("hashes", ()):
        fs_target_path = target + "/" + target_path
        if _check_exists(fs_target_path, short_hash):
            print("Exists:", fs_target_path)
        else:
            file_url = "{}/file/{}/{}".format(index, short_hash[:2], short_hash)
            if not _download_file(file_url, fs_target_path):
                print("File not found: {} {}".format(target_path, short_hash))
                return False

    slash = package_json_url.rfind("/")
    base_url = package_json_url[:slash] if slash >= 0 else ""
    for target_path, url in package_json.get("urls", ()):
        fs_target_path = target + "/" + target_path
        is_full_url = any(url.startswith(p) for p in _ALLOWED_MIP_URL_PREFIXES)
        if base_url and not is_full_url:
            url = "{}/{}".format(base_url, url)
        if not _download_file(_rewrite_url(url, version), fs_target_path):
            print("File not found: {} {}".format(target_path, url))
            return False

    for dep, dep_version in package_json.get("deps", ()):
        if not _install_package(dep, index, target, dep_version, mpy):
            return False
    return True


def _install_package(package, index, target, version, mpy):
    if any(package.startswith(p) for p in _ALLOWED_MIP_URL_PREFIXES):
        if package.endswith(".py") or package.endswith(".mpy"):
            print("Downloading {} to {}".format(package, target))
            return _download_file(
                _rewrite_url(package, version), target + "/" + package.rsplit("/")[-1]
            )
        if not package.endswith(".json"):
            if not package.endswith("/"):
                package += "/"
            package += "package.json"
        print("Installing {} to {}".format(package, target))
    else:
        if not version:
            version = "latest"
        print("Installing {} ({}) from {} to {}".format(package, version, index, target))
        mpy_version = (
            sys.implementation._mpy & 0xFF
            if mpy and hasattr(sys.implementation, "_mpy")
            else "py"
        )
        package = "{}/package/{}/{}/{}.json".format(index, mpy_version, package, version)
    return _install_json(package, index, target, version, mpy)


def _default_target():
    for p in sys.path:
        if p and not p.startswith("/rom") and p.endswith("/lib"):
            return p
    return None


def install(package, index=None, target=None, version=None, mpy=True):
    if not target:
        target = _default_target()
        if not target:
            print("Unable to find lib dir in sys.path")
            return False
    if not index:
        index = _PACKAGE_INDEX
    if _install_package(package, index.rstrip("/"), target, version, mpy):
        print("Done")
        return True
    print("Package may be partially installed")
    return False


def _usage():
    print("Usage: pip <command> [options] <package>...")
    print("       micropython -m mip install [options] <package>...")
    print("")
    print("Commands:")
    print("  install      Install MicroPython packages")
    print("  list         List Python modules installed in library directories")
    print("")
    print("Install options:")
    print("  -t, --target DIR     Install into DIR instead of the default lib dir")
    print("  -i, --index URL      Use a custom package index")
    print("  --no-mpy             Install .py source files")
    print("  --mpy                Install .mpy bytecode when available (default)")
    print("")
    print("Packages may be index names (pkg or pkg@version), github:user/repo/path,")
    print("or full http(s) URLs to a .py/.mpy file or package.json.")


def _scan_modules(root, prefix=""):
    try:
        names = os.listdir(root)
    except OSError:
        return
    for name in names:
        if name.startswith("."):
            continue
        path = root + "/" + name
        try:
            st = os.stat(path)
        except OSError:
            continue
        # Directories are reported by trying listdir (VFS stat flags vary).
        is_dir = False
        try:
            os.listdir(path)
            is_dir = True
        except OSError:
            is_dir = False
        if is_dir:
            _scan_modules(path, prefix + name + "/")
        elif name.endswith(".py") or name.endswith(".mpy"):
            base = name.rsplit(".", 1)[0]
            if base == "__init__":
                if prefix:
                    print(prefix[:-1])
            elif prefix:
                print(prefix + base)
            else:
                print(base)


def list_installed(target=None):
    dirs = []
    if target:
        dirs.append(target)
    else:
        for p in sys.path:
            if p and not p.startswith("/rom") and p != ".frozen" and p not in dirs:
                dirs.append(p)
    found = False

    class _Collect:
        pass

    for d in dirs:
        # Print module names; skip empty/nonexistent directories.
        try:
            os.listdir(d)
        except OSError:
            continue
        if d:
            print("# " + d)
            _scan_modules(d)
            found = True
    if not found:
        print("No library directories found")


def _parse_install(argv):
    target = None
    index = None
    mpy = True
    packages = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ("-h", "--help"):
            _usage()
            return 0
        if a in ("-t", "--target"):
            i += 1
            if i >= len(argv):
                print("pip: option", a, "requires an argument")
                return 2
            target = argv[i]
        elif a.startswith("--target="):
            target = a.split("=", 1)[1]
        elif a in ("-i", "--index"):
            i += 1
            if i >= len(argv):
                print("pip: option", a, "requires an argument")
                return 2
            index = argv[i]
        elif a.startswith("--index="):
            index = a.split("=", 1)[1]
        elif a == "--no-mpy":
            mpy = False
        elif a == "--mpy":
            mpy = True
        elif a in ("-U", "--upgrade", "-q", "--quiet"):
            pass
        elif a.startswith("-"):
            print("pip: unknown option", a)
            return 2
        else:
            packages.append(a)
        i += 1
    if not packages:
        print("pip: missing package name")
        return 2
    ok = True
    for package in packages:
        version = None
        if "@" in package:
            package, version = package.rsplit("@", 1)
        elif "==" in package:
            package, version = package.rsplit("==", 1)
        if not install(package, index, target, version, mpy):
            ok = False
    return 0 if ok else 1


def main(argv=None):
    if argv is None:
        argv = sys.argv[1:]
    if not argv or argv[0] in ("-h", "--help", "help"):
        _usage()
        return 0
    if argv[0] in ("-V", "--version", "version"):
        print("pip (MicroPython mip) " + _VERSION)
        return 0
    cmd = argv[0]
    if cmd == "install":
        return _parse_install(argv[1:])
    if cmd == "list":
        target = None
        args = argv[1:]
        j = 0
        while j < len(args):
            if args[j] in ("-t", "--target") and j + 1 < len(args):
                target = args[j + 1]
                j += 2
            else:
                print("pip list: unknown option", args[j])
                return 2
        list_installed(target)
        return 0
    print('pip: unknown command "{}"'.format(cmd))
    _usage()
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
