"""Restore the pinned MoltenVK static library for arm64 iPhoneOS."""

from hashlib import sha256
from pathlib import Path
import shutil
import tarfile
from tempfile import TemporaryDirectory
from urllib.request import urlopen


VERSION = "1.4.2"
URL = f"https://github.com/KhronosGroup/MoltenVK/releases/download/v{VERSION}/MoltenVK-ios.tar"
ARCHIVE_SHA256 = "b5d947b1660e6e9fed40b9cd2387e160aaab9e80b775c0cef7e14059405178c1"
FILES = {
    "libMoltenVK.a": (
        "MoltenVK/MoltenVK/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a",
        "245e7e05926c55ae97ace1b1822190139d87bda5aaefbcfd2f5156e1287f448b",
    ),
    "LICENSE": (
        "MoltenVK/LICENSE",
        "cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30",
    ),
}


def matches(path: Path, digest: str) -> bool:
    return path.is_file() and sha256(path.read_bytes()).hexdigest() == digest


def restore_moltenvk(dependencies: Path) -> Path:
    root = dependencies / f"moltenvk-{VERSION}"
    if all(matches(root / name, digest) for name, (_, digest) in FILES.items()):
        return root

    dependencies.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".moltenvk-", dir=dependencies) as staging:
        temporary = Path(staging)
        archive_path = temporary / "MoltenVK-ios.tar"
        with urlopen(URL, timeout=60) as response, archive_path.open("wb") as output:
            shutil.copyfileobj(response, output)
        if not matches(archive_path, ARCHIVE_SHA256):
            raise ValueError("MoltenVK iPhoneOS archive does not match the pinned checksum")

        with tarfile.open(archive_path, "r:*") as archive:
            for name, (member, digest) in FILES.items():
                source = archive.extractfile(member)
                if source is None:
                    raise ValueError(f"Missing MoltenVK SDK file {member}")
                file = temporary / name
                with source, file.open("wb") as output:
                    shutil.copyfileobj(source, output)
                if not matches(file, digest):
                    raise ValueError(f"MoltenVK SDK file {member} has an unexpected checksum")
        root.mkdir(parents=True, exist_ok=True)
        for name in FILES:
            (temporary / name).replace(root / name)
    return root
