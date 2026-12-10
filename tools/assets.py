#!/usr/bin/env python3
"""Import OBJ recipes, cook native meshes and package them reproducibly."""
import argparse
import hashlib
import json
import os
import re
import subprocess
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


def sha(data):
    return hashlib.sha256(data).hexdigest()


def json_data(value):
    return (json.dumps(value, indent=2, sort_keys=True) + "\n").encode()


def inside(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root) or not path.is_file():
        raise ValueError(f"expected a file within the source directory: {relative}")
    return path


def sources(root, relative):
    obj = inside(root, relative)
    if obj.suffix.lower() != ".obj":
        raise ValueError("expected Wavefront OBJ")
    result = {obj.relative_to(root).as_posix(): sha(obj.read_bytes())}
    for line in obj.read_text(encoding="utf-8").splitlines():
        fields = line.split("#", 1)[0].split()
        if not fields or fields[0] != "mtllib":
            continue
        for name in fields[1:]:
            if not re.fullmatch(r"[A-Za-z0-9_.-]+\.mtl", name, re.I):
                raise ValueError("MTL references must be companion filenames")
            material = inside(root, obj.parent / name)
            result[material.relative_to(root).as_posix()] = sha(material.read_bytes())
    return result


def mesh_name(asset_id):
    if not re.fullmatch(r"[a-z0-9][a-z0-9_.-]{0,62}", asset_id):
        raise ValueError("invalid asset ID")
    return asset_id + ".rmesh"


def publish(destination, producer):
    destination.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=destination.parent, delete=False) as temporary:
        stage = Path(temporary.name)
    try:
        producer(stage)
        os.replace(stage, destination)
    finally:
        stage.unlink(missing_ok=True)


def import_asset(args):
    root = args.root.resolve()
    mesh_name(args.id)
    source = inside(root, args.source).relative_to(root).as_posix()
    recipe = {"version": 1, "id": args.id, "source": source, "inputs": sources(root, source)}
    publish(args.recipe, lambda path: path.write_bytes(json_data(recipe)))
    return recipe


def cook(args):
    root = args.root.resolve()
    recipe = json.loads(args.recipe.read_bytes())
    if recipe["version"] != 1 or recipe["inputs"] != sources(root, recipe["source"]):
        raise ValueError("asset input changed since import")
    output = args.output / mesh_name(recipe["id"])

    def compile_mesh(destination):
        process = subprocess.run(
            [str(args.studio.resolve()), "cook-mesh", str(inside(root, recipe["source"])), str(destination)],
            capture_output=True, text=True, check=False,
        )
        if process.returncode:
            raise ValueError(process.stdout or process.stderr)
        if sources(root, recipe["source"]) != recipe["inputs"]:
            raise ValueError("asset input changed during cook")

    publish(output, compile_mesh)
    return {"id": recipe["id"], "output": str(output), "sha256": sha(output.read_bytes())}


def entries(root):
    root = root.resolve()
    return [(p.name, inside(root, p.name).read_bytes()) for p in sorted(root.glob("*.rmesh"))]


def package(args):
    data = entries(args.cooked)
    if not data:
        raise ValueError("no cooked meshes to package")
    manifest = {"version": 1, "files": {name: sha(content) for name, content in data}}

    def archive(destination):
        with ZipFile(destination, "w", compression=ZIP_DEFLATED) as output:
            for name, content in [("manifest.json", json_data(manifest)), *data]:
                info = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                info.external_attr = 0o100644 << 16
                output.writestr(info, content, compress_type=ZIP_DEFLATED, compresslevel=9)

    publish(args.package, archive)
    return manifest


def verify(args):
    with ZipFile(args.package) as archive:
        manifest = json.loads(archive.read("manifest.json"))
        names = archive.namelist()
        files = manifest["files"]
        if manifest["version"] != 1 or sorted(names) != sorted(["manifest.json", *files]):
            raise ValueError("file list differs from manifest")
        for name, expected in files.items():
            if name != mesh_name(Path(name).stem) or archive.getinfo(name).file_size > 12 * 1024 * 1024:
                raise ValueError(f"invalid packaged mesh: {name}")
            if sha(archive.read(name)) != expected:
                raise ValueError(f"asset hash mismatch: {name}")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    importer = commands.add_parser("import")
    importer.add_argument("root", type=Path)
    importer.add_argument("source")
    importer.add_argument("id")
    importer.add_argument("recipe", type=Path)
    cooker = commands.add_parser("cook")
    for name in ("studio", "root", "recipe", "output"):
        cooker.add_argument(name, type=Path)
    packager = commands.add_parser("package")
    packager.add_argument("cooked", type=Path)
    packager.add_argument("package", type=Path)
    commands.add_parser("verify").add_argument("package", type=Path)
    args = parser.parse_args()
    try:
        result = {"import": import_asset, "cook": cook, "package": package, "verify": verify}[args.command](args)
        print(json.dumps({"ok": True, **result}, indent=2))
    except (OSError, ValueError, KeyError) as error:
        print(json.dumps({"ok": False, "error": str(error)}))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
