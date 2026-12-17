#!/usr/bin/env python3
"""
Query the ProtonVPN public apt repository and print download URLs for
proton-vpn-cli at the requested version and all of its ProtonVPN Python
dependencies (those not available on PyPI).

Usage:
    python3 fetch-cli-debs.py <cli_version> [deb_arch]

deb_arch is the Debian architecture of the native packages to fetch (amd64 or
arm64). It defaults to the architecture of the machine running the script.

Output: one HTTPS URL per line, suitable for wget.
"""

import functools
import platform
import re
import sys
import urllib.request

REPO_BASE = "https://repo.protonvpn.com/debian"

# Debian architecture names for the CPUs the AppImages are built for.
DEB_ARCH_FOR_MACHINE = {"x86_64": "amd64", "aarch64": "arm64"}

# ProtonVPN Python packages to pull from the apt repo (not on PyPI).
# Packages are resolved in this order; each one's .deb is output.
PROTON_PYTHON_DEPS = [
    "python3-proton-core",
    "python3-proton-keyring-linux",
    "python3-proton-keyring-linux-secretservice",
    "python3-proton-vpn-api-core",
    "python3-proton-vpn-session",
    "python3-proton-vpn-logger",
    "python3-proton-vpn-connection",
    # python3-proton-vpn-local-agent is intentionally absent: api-core >= 5.5
    # ships it built in (proton.vpn.platform.local_agent, inside its own
    # native platform.abi3.so) and declares Replaces: on the old package.
]


def fetch_text(url: str) -> str:
    req = urllib.request.Request(url, headers={"User-Agent": "Debian APT-HTTP/1.3"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read().decode()


def parse_packages(text: str) -> dict[str, list[dict]]:
    """Parse a Debian Packages file into {name: [entry, ...]}."""
    pkgs: dict[str, list[dict]] = {}
    for block in text.split("\n\n"):
        block = block.strip()
        if not block:
            continue
        entry: dict[str, str] = {}
        for line in block.split("\n"):
            if ":" in line:
                k, _, v = line.partition(":")
                entry[k.strip()] = v.strip()
        name = entry.get("Package", "")
        if name:
            pkgs.setdefault(name, []).append(entry)
    return pkgs


def _char_order(c: str) -> int:
    """dpkg's order of a non-digit character: "~" before anything, even the
    end of the version, then letters, then everything else."""
    if c == "~":
        return -1
    if c.isascii() and c.isalpha():
        return ord(c)
    return ord(c) + 256


def _compare_part(a: str, b: str) -> int:
    """Compares two upstream versions (or revisions) the way dpkg does."""
    i = j = 0
    while i < len(a) or j < len(b):
        # The non-digit run, character by character; the end orders as 0.
        while (i < len(a) and not a[i].isdigit()) or (j < len(b) and not b[j].isdigit()):
            ac = _char_order(a[i]) if i < len(a) and not a[i].isdigit() else 0
            bc = _char_order(b[j]) if j < len(b) and not b[j].isdigit() else 0
            if ac != bc:
                return ac - bc
            if i < len(a) and not a[i].isdigit():
                i += 1
            if j < len(b) and not b[j].isdigit():
                j += 1
        # Then the digit run, as a number.
        start_a, start_b = i, j
        while i < len(a) and a[i].isdigit():
            i += 1
        while j < len(b) and b[j].isdigit():
            j += 1
        number_a = int(a[start_a:i] or "0")
        number_b = int(b[start_b:j] or "0")
        if number_a != number_b:
            return number_a - number_b
    return 0


def debian_compare(a: str, b: str) -> int:
    """Negative, zero or positive as Debian version `a` is lower than, equal
    to or higher than `b` (epoch, upstream version, revision), so that
    7.0.0~rc1 < 7.0.0 and 8.0.0~ is below every 8.0.0 release."""
    def split(version: str) -> tuple[int, str, str]:
        epoch, _, rest = version.partition(":") if ":" in version else ("0", "", version)
        upstream, _, revision = rest.rpartition("-") if "-" in rest else (rest, "", "")
        return int(epoch or "0"), upstream, revision

    epoch_a, upstream_a, revision_a = split(a)
    epoch_b, upstream_b, revision_b = split(b)
    if epoch_a != epoch_b:
        return epoch_a - epoch_b
    return _compare_part(upstream_a, upstream_b) or _compare_part(revision_a, revision_b)


# A Depends relation's operators, and which comparison results satisfy them.
RELATIONS = {
    ">=": lambda c: c >= 0,
    ">>": lambda c: c > 0,
    "<=": lambda c: c <= 0,
    "<<": lambda c: c < 0,
    "=":  lambda c: c == 0,
}
RELATION = re.compile(r"^([\w.+\-:]+)\s*(?:\(\s*(>=|>>|<=|<<|=)\s*([^)\s]+)\s*\))?")


def version_bounds(depends: str) -> dict[str, list[tuple[str, str]]]:
    """Every package a Depends field names, with its (operator, version)
    bounds; a package named twice, as in "api-core (>= 7.0.0~), api-core
    (<< 8.0.0~)", gets both."""
    bounds: dict[str, list[tuple[str, str]]] = {}
    for dep in depends.split(","):
        # The first of a "a | b" choice is the one bundled.
        match = RELATION.match(dep.split("|")[0].strip())
        if match is None:
            continue
        name, operator, version = match.groups()
        bounds.setdefault(name, [])
        if operator is not None:
            bounds[name].append((operator, version))
    return bounds


def satisfies(version: str, bounds: list[tuple[str, str]]) -> bool:
    return all(RELATIONS[operator](debian_compare(version, bound)) for operator, bound in bounds)


def latest_satisfying(name: str, entries: list[dict], bounds: list[tuple[str, str]]) -> dict:
    by_version = functools.cmp_to_key(lambda a, b: debian_compare(a.get("Version", "0"), b.get("Version", "0")))
    valid = [e for e in entries if satisfies(e.get("Version", "0"), bounds)]
    if not valid:
        # Fail the build rather than bundle a version the CLI declares
        # incompatible: it would build cleanly and then crash at runtime.
        wanted = " and ".join(f"{operator} {version}" for operator, version in bounds)
        newest = max(entries, key=by_version)
        sys.exit(f"ERROR: no {name} version satisfies {wanted} "
                 f"(newest in repo: {newest.get('Version', '?')})")
    return max(valid, key=by_version)


def deb_url(entry: dict) -> str:
    return f"{REPO_BASE}/{entry['Filename']}"


def main() -> None:
    if len(sys.argv) not in (2, 3):
        print(f"Usage: {sys.argv[0]} <cli_version> [deb_arch]", file=sys.stderr)
        sys.exit(1)

    cli_version = sys.argv[1]
    if len(sys.argv) == 3:
        deb_arch = sys.argv[2]
    else:
        deb_arch = DEB_ARCH_FOR_MACHINE.get(platform.machine(), "")
    if deb_arch not in DEB_ARCH_FOR_MACHINE.values():
        print(f"ERROR: unsupported architecture '{deb_arch or platform.machine()}' "
              f"(supported: {', '.join(DEB_ARCH_FOR_MACHINE.values())})", file=sys.stderr)
        sys.exit(1)

    all_pkgs  = parse_packages(fetch_text(f"{REPO_BASE}/dists/stable/main/binary-all/Packages"))
    arch_pkgs = parse_packages(fetch_text(f"{REPO_BASE}/dists/stable/main/binary-{deb_arch}/Packages"))

    # Find the exact CLI .deb
    cli_entries = [e for e in all_pkgs.get("proton-vpn-cli", [])
                   if e.get("Version") == cli_version]
    if not cli_entries:
        print(f"ERROR: proton-vpn-cli {cli_version} not found in repo", file=sys.stderr)
        sys.exit(1)
    cli_entry = cli_entries[0]
    print(deb_url(cli_entry))

    # The versions the CLI accepts of each package it depends on
    bounds = version_bounds(cli_entry.get("Depends", ""))

    # Resolve each ProtonVPN Python dependency
    for dep_name in PROTON_PYTHON_DEPS:
        # Search both indexes together: a package can move between them when
        # it gains native code (api-core went from binary-all to the
        # architecture-specific index at 5.5), leaving older versions behind
        # in binary-all.
        entries = all_pkgs.get(dep_name, []) + arch_pkgs.get(dep_name, [])
        if not entries:
            print(f"WARNING: {dep_name} not found in repo, skipping", file=sys.stderr)
            continue
        print(deb_url(latest_satisfying(dep_name, entries, bounds.get(dep_name, []))))


if __name__ == "__main__":
    main()
