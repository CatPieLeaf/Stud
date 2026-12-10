# Gentoo

A Portage overlay with two packages. The main README says how to add it.

| package | what it does |
|---------|--------------|
| `games-util/stud` | builds everything from source. Needs the network while it builds, since Rosemary and its git dependencies are fetched then. |
| `games-util/stud-bin` | installs the release archive CI built from the tag, with the launcher built here against the system's Qt. |

`build-package.sh` builds `games-util/stud` as a binary package (`.gpkg.tar`) inside a
`gentoo/stage3` container, from the tree it is run on:

```sh
podman run --rm -v "$PWD":/work:ro,z -v "$PWD/out":/out:z \
  docker.io/gentoo/stage3:latest /work/packaging/gentoo/build-package.sh 2.0.9 /out
```

The release workflow runs it and attaches the package to the release. It also renames the
ebuilds to the new version (`tools/bump-version.py`) and writes both `Manifest` files
(`tools/fill-release-checksums.py`), so neither is edited by hand.
