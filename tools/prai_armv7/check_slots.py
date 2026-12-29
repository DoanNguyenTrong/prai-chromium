#!/usr/bin/env python3
"""Check the renderer-slot backport against the current source tree."""
import ast
import os
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import jinja2

HERE = Path(__file__).resolve().parent
BASE = "base/android/java/src/org/chromium/base/process_launcher/"
PUBLIC = "content/public/android/"
JAVA = PUBLIC + "java/src/org/chromium/content/"
SHELL = "content/shell/android/"
TEMPLATE = SHELL + "shell_apk/AndroidManifest.xml.jinja2"
TEST = SHELL + "javatests/AndroidManifest.xml"
LAUNCHER = JAVA + "browser/ChildProcessLauncherHelperImpl.java"
SERVICE = JAVA + "app/SandboxedProcessService.java"
KEY = "org.chromium.content.browser.NUM_SANDBOXED_SERVICES"
PREFIX = "org.chromium.content.app.SandboxedProcessService"
ANDROID = "{http://schemas.android.com/apk/res/android}"


def check_manifests(root):
    shared = PUBLIC + "sandboxed_services.gni"
    count = int(re.search(r"content_sandboxed_service_count = (\d+)", (root / shared).read_text())[1])
    assert count == 2
    public = (root / PUBLIC / "BUILD.gn").read_text()
    shell = (root / SHELL / "BUILD.gn").read_text()
    for build in (public, shell):
        assert f'import("//{shared}")' in build
    assert '"$content_sandboxed_service_count",' in public
    assert '":generate_sandboxed_service_srcjar",' in public

    # Read the generator's class template without running any downloaded Python.
    tree = ast.parse((root / PUBLIC / "generate_child_service.py").read_text())
    generator = next(f for f in tree.body if getattr(f, "name", "") == "GenerateService")
    source = ast.literal_eval(generator.body[0].value)
    for i in range(count):
        name = f"SandboxedProcessService{i}"
        assert f"class {name} extends SandboxedProcessService" in source.format(i)
    env = jinja2.Environment(loader=jinja2.FileSystemLoader(root), autoescape=True)
    for name, path in (("content_shell_manifest", TEMPLATE), ("content_shell_test_manifest", TEST)):
        block = shell.split(f'jinja_template("{name}") {{')[1].split("\n}")[0]
        params = dict(re.findall(r'"(\w+)=([^"]+)"', block))
        assert params["sandboxed_service_count"] == "$content_sandboxed_service_count"
        params["sandboxed_service_count"] = str(count)
        app = ET.fromstring(env.get_template(path).render(**params)).find("application")
        metadata = {e.get(ANDROID+"name"): e.get(ANDROID+"value") for e in app.findall("meta-data")}
        assert metadata[KEY] == str(count)
        slots = [e for e in app.findall("service") if e.get(ANDROID+"name").startswith(PREFIX)]
        assert len(slots) == count
        for i, slot in enumerate(slots):
            assert slot.get(ANDROID+"name") == PREFIX + str(i)
            assert slot.get(ANDROID+"process") == f":sandboxed_process{i}"
            assert slot.get(ANDROID+"exported") == "false"
            assert slot.get(ANDROID+"isolatedProcess") == "true"
    return count


def check_java(root, count, temp):
    launcher = (root / LAUNCHER).read_text()
    service = (root / SERVICE).read_text()
    fixed = (root / BASE / "ChildConnectionAllocator.java").read_text()
    bind = (root / BASE / "BindService.java").read_text()
    assert "/* instanceName= */ null," in fixed.split("class FixedSizeAllocatorImpl")[1].split(
        "class VariableSizeAllocatorImpl")[0]
    assert re.search(r"SDK_INT >= Build.VERSION_CODES.Q\s+&& sSandboxedChildConnectionRanking", launcher)
    flags = (root / BASE / "LegacyChildServiceConnectionController.java").read_text()
    assert re.search(r"SDK_INT >= Build.VERSION_CODES.Q\) \{\s+flags \|= Context.BIND_NOT_PERCEPTIBLE", flags)
    assert f'"{KEY}"' in launcher
    # Compile the patched methods verbatim against small host doubles for Android and Mojo.
    start = launcher.index("    private static ChildConnectionAllocator createFixedSandboxedAllocator")
    method = launcher[start:launcher.index("\n    }", start) + 6]
    routing = launcher.split("case ServiceType.SANDBOXED:")[1]
    branch = "if " + routing.split("} else if ")[1].split("} else {")[0] + "}"
    assert "if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q)" in branch
    assert "ChildConnectionAllocator.createVariableSize(" in routing.split(branch)[1]
    direct = bind.index("    private static boolean bindServiceByCall")
    binding = bind[bind.index("    static boolean doBindService("):bind.index("    @RequiresApi(Build.VERSION_CODES.Q)")]
    binding += bind[direct:bind.index("\n    }", direct) + 6]

    create = service[service.index("    @Override"):service.rindex("}")]
    source = (HERE / "SlotTest.java.in").read_text()
    source = source.replace("// ALLOCATOR", method).replace("// BRANCH", branch)
    source = source.replace("// ON_CREATE", create).replace("SLOT_COUNT", str(count))
    source = source.replace("// BIND", binding)
    (temp / "SlotTest.java").write_text(source)
    java = Path(os.environ["JAVA_HOME"]) / "bin" if os.getenv("JAVA_HOME") else Path()
    subprocess.run([str(java / "javac"), "SlotTest.java"], cwd=temp, check=True)
    subprocess.run([str(java / "java"), "-ea", "SlotTest"], cwd=temp, check=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required. Run Python without -O.")
    root = HERE.parents[1]
    with tempfile.TemporaryDirectory(prefix="chromium-slots-") as temp:
        check_java(root, check_manifests(root), Path(temp))
    print("PASS: ContentShell manifest, renderer selection, binding and UID tests")
