#!/usr/bin/env python3
"""Put a release's real checksums into the AUR, Gentoo and Flatpak recipes.

Seven files name something by URL and carry a digest for it: the two AUR
PKGBUILDs, the two Gentoo Manifests, the Flathub manifest, the flake, and the cpak manifest (whose image must
be pinned to a digest, not a tag, before `cpak lock` will accept it). The checksums cannot live in the
tree, because they belong to one specific release, re-cutting a tag
changes both, so they sit as placeholders until a release exists, and
this fills them in from the one that does.

The release workflow runs it after every published release and commits
the result to main (the `checksums` job). By hand, to redo one:

    tools/fill-release-checksums.py 2.1.4

With no network (or to redo it from values already in hand):

    tools/fill-release-checksums.py 2.1.4 --source-sha <hex> --archive-sha <hex>

`--check` reports what is filled in and what is still a placeholder,
without writing anything.
"""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

REPO = "CatPieLeaf/Stud"
ROOT = Path(__file__).resolve().parent.parent

MANIFEST = ROOT / "packaging/flatpak/io.github.catpieleaf.Stud.yml"
FLAKE = ROOT / "flake.nix"
CPAK = ROOT / "cpak.json"
PKGBUILD = ROOT / "packaging/aur/PKGBUILD"
PKGBUILD_BIN = ROOT / "packaging/aur/PKGBUILD.stud-bin"
GENTOO = ROOT / "packaging/gentoo/games-util"

HEX = re.compile(r"^[0-9a-f]{64}$")


def digest_of(url: str) -> str:
    h = hashlib.sha256()
    with urllib.request.urlopen(url) as response:
        for chunk in iter(lambda: response.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def registry_digest(repo: str, tag: str) -> str:
    """The published image's own digest, straight from the registry.

    Anonymous pull token, then the manifest's Docker-Content-Digest. Only
    ghcr is handled, which is the only registry this project pushes to;
    anything else returns empty and leaves the image on its tag.
    """
    if not repo.startswith("ghcr.io/"):
        return ""
    name = repo[len("ghcr.io/"):]
    try:
        with urllib.request.urlopen(
                f"https://ghcr.io/token?scope=repository:{name}:pull&service=ghcr.io") as r:
            token = json.load(r)["token"]
        request = urllib.request.Request(
            f"https://ghcr.io/v2/{name}/manifests/{tag}",
            headers={"Authorization": f"Bearer {token}",
                     "Accept": "application/vnd.oci.image.manifest.v1+json, "
                               "application/vnd.oci.image.index.v1+json"})
        with urllib.request.urlopen(request) as r:
            return r.headers.get("Docker-Content-Digest", "")
    except Exception as exc:  # noqa: BLE001, report and carry on
        print(f"could not read the image digest ({exc}); left on its tag", file=sys.stderr)
        return ""


def report_change(where: str, what: str, old: str, new: str) -> None:
    """Say when a value is REPLACED, not merely written.

    A changed sum means the file it describes was republished, which is
    worth seeing go past: it is also what a wrong --tag looks like.
    """
    if old == new:
        return
    if HEX.match(old):
        print(f"{where}: {what} changed\n    {old}\n -> {new}")
    else:
        print(f"{where}: {what} filled in")


def regenerate_srcinfo() -> bool:
    """Rewrite both .SRCINFO files, which carry the sums just filled in.

    The AUR reads .SRCINFO and not the PKGBUILD, so a stale one publishes
    the wrong version and the wrong checksums. makepkg is Arch's, so this
    uses it where it exists and an archlinux container otherwise, the
    same thing the release workflow does to check they are current.
    """
    pairs = (("PKGBUILD", ".SRCINFO"), ("PKGBUILD.stud-bin", ".SRCINFO.stud-bin"))
    aur = ROOT / "packaging/aur"
    if shutil.which("makepkg"):
        for pkgbuild, srcinfo in pairs:
            shutil.copy(aur / pkgbuild, aur / "PKGBUILD.tmp")
            out = subprocess.run(["makepkg", "--printsrcinfo", "-p", "PKGBUILD.tmp"],
                                 cwd=aur, capture_output=True, text=True)
            (aur / "PKGBUILD.tmp").unlink()
            if out.returncode != 0:
                print(f"makepkg failed for {pkgbuild}: {out.stderr.strip()}", file=sys.stderr)
                return False
            (aur / srcinfo).write_text(out.stdout)
            print(f".SRCINFO:        {srcinfo} regenerated")
        return True
    if shutil.which("podman"):
        script = (
            "pacman -Syu --noconfirm --needed base-devel >/dev/null 2>&1; useradd -m b; "
            'for p in "PKGBUILD:.SRCINFO" "PKGBUILD.stud-bin:.SRCINFO.stud-bin"; do '
            'install -o b -m644 /work/packaging/aur/${p%%:*} /home/b/PKGBUILD; '
            'su b -c "cd /home/b && makepkg --printsrcinfo" > /work/packaging/aur/${p##*:}; done')
        rc = subprocess.run(["podman", "run", "--rm", "-v", f"{ROOT}:/work:z",
                             "docker.io/library/archlinux:base-devel", "sh", "-c", script],
                            capture_output=True).returncode
        if rc != 0:
            print("the archlinux container could not regenerate the .SRCINFO files",
                  file=sys.stderr)
            return False
        print(".SRCINFO:        both regenerated (archlinux container)")
        return True
    print("neither makepkg nor podman is available, regenerate the .SRCINFO files by hand:",
          file=sys.stderr)
    print("  makepkg --printsrcinfo > packaging/aur/.SRCINFO", file=sys.stderr)
    print("  makepkg --printsrcinfo > packaging/aur/.SRCINFO.stud-bin", file=sys.stderr)
    return False


def write_gentoo_manifests(tag: str) -> bool:
    """Write both ebuilds' Manifest: what they download, with its size and two digests."""
    source = f"https://github.com/{REPO}/archive/refs/tags/{tag}.tar.gz"
    archive = f"https://github.com/{REPO}/releases/download/{tag}/stud-{tag}-x86_64.tar.zst"
    lines: dict[str, str] = {}

    def line(name: str, url: str) -> str:
        if name not in lines:
            blake, sha, size = hashlib.blake2b(), hashlib.sha512(), 0
            with urllib.request.urlopen(url) as response:
                for chunk in iter(lambda: response.read(1 << 20), b""):
                    blake.update(chunk)
                    sha.update(chunk)
                    size += len(chunk)
            lines[name] = f"DIST {name} {size} BLAKE2B {blake.hexdigest()} SHA512 {sha.hexdigest()}"
        return lines[name]

    for package in ("stud", "stud-bin"):
        ebuild = GENTOO / package / f"{package}-{tag}.ebuild"
        if not ebuild.exists():
            print(f"{package}: no ebuild for {tag}", file=sys.stderr)
            return False
        files = [line(f"stud-{tag}.tar.gz", source)]
        for name, repo, v in (("miniz", "richgel999/miniz", ""), ("mimalloc", "microsoft/mimalloc", "v")):
            version = re.search(rf'^{name.upper()}_PV="(.+)"$', ebuild.read_text(), re.M).group(1)
            files.append(line(f"{name}-{version}.tar.gz",
                              f"https://github.com/{repo}/archive/refs/tags/{v}{version}.tar.gz"))
        if package == "stud-bin":
            files.append(line(f"stud-{tag}-x86_64.tar.zst", archive))
        (GENTOO / package / "Manifest").write_text("\n".join(sorted(files)) + "\n")
        print(f"Gentoo:          {package} Manifest written")
    return True


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("tag", help="the published tag, e.g. 1.1.5")
    ap.add_argument("--source-sha", help="sha256 of the tag's source tarball")
    ap.add_argument("--archive-sha", help="sha256 of stud-<tag>-x86_64.tar.zst")
    ap.add_argument("--image-digest", help="sha256:... of the published cpak image")
    ap.add_argument("--check", action="store_true", help="report, do not write")
    args = ap.parse_args()

    if args.check:
        for path in (MANIFEST, PKGBUILD, PKGBUILD_BIN):
            text = path.read_text()
            pending = text.count("PLACEHOLDER_") + text.count("'SKIP'")
            print(f"{path.relative_to(ROOT)}: {'filled' if pending == 0 else f'{pending} placeholder(s)'}")
        image = json.loads(CPAK.read_text())["image"]
        pinned = "@sha256:" in image
        print(f"{CPAK.relative_to(ROOT)}: {'pinned' if pinned else 'on a tag'} ({image})")

        # A rebuilt release republishes the image under the same tag; a stale pin installs the old Stud.
        stale = False
        if pinned:
            repo, _, digest = image.partition("@")
            published = registry_digest(repo, args.tag)
            if published and published != digest:
                print(f"{CPAK.relative_to(ROOT)}: STALE. {args.tag} now publishes\n"
                      f"    {published}\n"
                      f"  refill with --image-digest {published}", file=sys.stderr)
                stale = True
        # Non-zero while anything is a placeholder, so it can gate a release step.
        pending = any("PLACEHOLDER_" in p.read_text() or "'SKIP'" in p.read_text()
                      for p in (MANIFEST, PKGBUILD, PKGBUILD_BIN))
        return 1 if (pending or not pinned or stale) else 0

    source_sha = args.source_sha
    archive_sha = args.archive_sha
    if source_sha is None:
        source_sha = digest_of(f"https://github.com/{REPO}/archive/refs/tags/{args.tag}.tar.gz")
        print(f"source tarball:  {source_sha}")
    if archive_sha is None:
        archive_sha = digest_of(
            f"https://github.com/{REPO}/releases/download/{args.tag}/stud-{args.tag}-x86_64.tar.zst")
        print(f"release archive: {archive_sha}")
    for name, value in (("--source-sha", source_sha), ("--archive-sha", archive_sha)):
        if not HEX.match(value):
            print(f"{name} is not a sha256: {value}", file=sys.stderr)
            return 1

    # A rebuilt release republishes assets with new bytes, so sums are matched by
    # position, not placeholder, and filled values are rewritten too.

    # Only Stud's tarball; Rosemary's entries are update-flatpak-rosemary.sh's.
    text = MANIFEST.read_text()
    for url_marker, value in (
            (f"/archive/refs/tags/{args.tag}.tar.gz", source_sha),):
        pattern = re.compile(
            r"(url:\s*\S*" + re.escape(url_marker) + r"\s*\n\s*sha256:\s*)(\S+)")
        match = pattern.search(text)
        if match is None:
            print(f"{MANIFEST.name}: no source found for {url_marker}", file=sys.stderr)
            return 1
        report_change(MANIFEST.name, url_marker, match.group(2), value)
        text = pattern.sub(lambda m: m.group(1) + value, text, count=1)
    MANIFEST.write_text(text)

    # Rosemary is a flake input, moved by `nix flake update rosemary`.
    text = FLAKE.read_text()
    for url_marker, value in (
            (f"/archive/refs/tags/{args.tag}.tar.gz", source_sha),):
        pattern = re.compile(
            r'(url = "\S*' + re.escape(url_marker) + r'";\s*\n\s*sha256 = ")([0-9a-f]+)')
        match = pattern.search(text)
        if match is None:
            print(f"{FLAKE.name}: no source found for {url_marker}", file=sys.stderr)
            return 1
        report_change(FLAKE.name, url_marker, match.group(2), value)
        text = pattern.sub(lambda m: m.group(1) + value, text, count=1)
    FLAKE.write_text(text)

    text = PKGBUILD.read_text()
    single = re.compile(r"sha256sums=\('(\S+)'\)")
    match = single.search(text)
    if match is None:
        print(f"{PKGBUILD.name}: no sha256sums= line found", file=sys.stderr)
        return 1
    report_change(PKGBUILD.name, "source tarball", match.group(1), source_sha)
    PKGBUILD.write_text(single.sub(f"sha256sums=('{source_sha}')", text, count=1))

    # In source=() order: the release archive, then the tarball for building the launcher.
    text = PKGBUILD_BIN.read_text()
    pair = re.compile(r"sha256sums=\('(\S+)'\n(\s+)'(\S+)'\)")
    match = pair.search(text)
    if match is not None:
        report_change(PKGBUILD_BIN.name, "release archive", match.group(1), archive_sha)
        report_change(PKGBUILD_BIN.name, "source tarball", match.group(3), source_sha)
        PKGBUILD_BIN.write_text(pair.sub(
            f"sha256sums=('{archive_sha}'\n{match.group(2)}'{source_sha}')", text, count=1))
    else:
        print(f"{PKGBUILD_BIN.name}: no pair of sha256sums found", file=sys.stderr)
        return 1

    # `cpak lock` requires a digest-pinned image.
    image = json.loads(CPAK.read_text())["image"]
    repo = image.split("@", 1)[0].rsplit(":", 1)[0]
    # Must match what the registry serves for the tag: the local digest is lost when
    # the push re-encodes the image.
    published = registry_digest(repo, args.tag)
    if args.image_digest and published and args.image_digest != published:
        print(f"--image-digest {args.image_digest} is not what {repo}:{args.tag} "
              f"serves ({published})", file=sys.stderr)
        return 1
    digest = args.image_digest or published
    if digest:
        data = json.loads(CPAK.read_text())
        data["image"] = f"{repo}@{digest}"
        CPAK.write_text(json.dumps(data, indent=2) + "\n")
        print(f"cpak image:      {digest}")

        # Regenerated, since cpak checks the lock against the manifest. It also
        # resolves the image, so a failure stops before anything is committed.
        lock = ROOT / "cpak.lock.json"
        if shutil.which("cpak"):
            rc = subprocess.run(["cpak", "lock", str(CPAK)], cwd=ROOT).returncode
            print("cpak lock:       " + ("written" if rc == 0 else f"FAILED (rc={rc})"))
            if rc != 0:
                return 1
        elif lock.exists():
            print(f"cpak is not installed, {lock.name} is now STALE, regenerate it with "
                  "`cpak lock cpak.json`", file=sys.stderr)

    if not regenerate_srcinfo():
        return 1
    if not write_gentoo_manifests(args.tag):
        return 1
    print("\nDone. Commit these, then copy them to the AUR and Flathub repositories.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
