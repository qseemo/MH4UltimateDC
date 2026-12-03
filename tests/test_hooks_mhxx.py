"""MHXX's hook points: config/hooks_mhxx.txt and the HOOKS_MHXX table in port/src/hooks.cpp agree."""
from __future__ import annotations

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import recompile  # noqa: E402

HOOKS_TXT = os.path.join(ROOT, "config", "hooks_mhxx.txt")
HOOKS_CPP = os.path.join(ROOT, "port", "src", "hooks.cpp")


def _table(source: str, name: str) -> dict[str, int]:
    body = re.search(r"constexpr Hook " + name + r"\[\] = \{(.*?)\n\};", source, re.S)
    assert body, f"{name} not found in hooks.cpp"
    return {n: int(a, 16) for a, n in re.findall(r'\{(0x[0-9a-fA-F]+), "([^"]+)",', body.group(1))}


def test_mhxx_hook_file_matches_the_table():
    hooks = recompile.load_hooks(HOOKS_TXT)
    recompile.check_names(hooks, {})  # the names the recompiler accepts
    with open(HOOKS_CPP, encoding="utf-8") as f:
        table = _table(f.read(), "HOOKS_MHXX")
    assert {n: a for a, n in hooks.items()} == table
    # inside MHXX's code segment (text 0x00100000, 0xaf2438 bytes)
    assert all(0x00100000 <= a < 0x00100000 + 0xAF2438 and a % 4 == 0 for a in hooks)


def test_mhxx_hooks_reuse_the_port_names():
    """The frame rate and camera hooks keep MH4U's names, so the app's options act on both games."""
    with open(HOOKS_CPP, encoding="utf-8") as f:
        source = f.read()
    mh4u, mhxx = _table(source, "HOOKS"), _table(source, "HOOKS_MHXX")
    for name in ("sMain::updateFrameTiming", "sMhMain::frame", "uMhCamera::getProjMatrix"):
        assert name in mh4u and name in mhxx
    # the MH4U-only hooks (HUD, touch panels, quests) read MH4U's globals: not in MHXX's table
    for name in ("PanelManager::processTouch", "QuestHud::updatePanels", "nLayout::objectConstants"):
        assert name not in mhxx
