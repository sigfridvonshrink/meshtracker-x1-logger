# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""The corpus's own pieces: the tests as items, and the checks sphinx-needs cannot make by itself.

- **The tests.** Before the corpus is read, the tests' sources are searched for marks, each a comment on one line:
  a test's id, a colon, what the test shows, a full stop, the word Verifies, the rules' ids with commas between, a full
  stop. `_generated/tests.md` is written from them, one `tst` item a mark, which `verifies` the rules it names.
- **The checks**, each a warning, which fails the build:
  - a line of a test's source with a test's id on it that is no whole mark, which would never reach the corpus;
  - a test's id used by two marks;
  - a rule whose `verify` is `required` that no test verifies;
  - a consequence that follows from no item, and anything but a consequence that says it follows from one;
  - an id named in any file of the repository that is no item: a comment that cites a rule cites one that exists;
  - a rule cited by its old number (XL-…, XP-…) anywhere but in an item's `aliases`;
  - an option continued onto a second line, which sphinx-needs would silently drop.
"""
import os
import re
import subprocess

from sphinx.util import logging

LOG = logging.getLogger(__name__)
GENERATED = "_generated"
TEST_SOURCES = ("firmware/test/", "app/src/test/", "tools/test_")
ID = r"(?:RUL|CON|TST)-[a-z0-9_]+"
MARK = re.compile(r"(TST-[a-z0-9_]+): (.+?)\. Verifies ((?:RUL|CON)-[a-z0-9_]+(?:, (?:RUL|CON)-[a-z0-9_]+)*)\.\s*$")
OLD_NUMBER = re.compile(r"\bX[LP]-[0-9]+[a-z]?\b")


def _root(app):
    return os.path.dirname(str(app.srcdir).rstrip(os.sep))


def _tracked(root):
    """The repository's own text files, as git lists them; without git, the folders that hold them."""
    try:
        out = subprocess.run(["git", "ls-files"], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                             text=True, check=True).stdout.split("\n")
        names = [n for n in out if n]
    except (OSError, subprocess.CalledProcessError):
        names = []
        for top in ("firmware", "app/src", "tools", "docs", "spec", ".github", ".githooks"):
            for folder, dirs, files in os.walk(os.path.join(root, top)):
                dirs[:] = [d for d in dirs if d not in (".venv", "_build", GENERATED, ".pio", "out", "build")]
                names += [os.path.relpath(os.path.join(folder, f), root) for f in files]
        names += [f for f in os.listdir(root) if os.path.isfile(os.path.join(root, f))]
    for name in sorted(names):
        if name == "spec/needs.json" or name.startswith(("spec/" + GENERATED, "spec/_build")):
            continue
        try:
            with open(os.path.join(root, name), encoding="utf-8") as f:
                yield name, f.read().split("\n")
        except (OSError, UnicodeDecodeError):
            continue  # a picture, a jar, a file since removed


def _corpus_items(srcdir):
    """The id of every item in the corpus's sources, read from their `:id:` lines."""
    items = set()
    for name in sorted(os.listdir(srcdir)):
        if name.endswith(".md"):
            for line in open(os.path.join(srcdir, name), encoding="utf-8"):
                m = re.match(r":id:\s*(\S+)", line)
                if m:
                    items.add(m.group(1))
    return items


def _write_tests_page(app):
    root = _root(app)
    marks = {}
    for name, lines in _tracked(root):
        if not name.startswith(TEST_SOURCES):
            continue
        for number, line in enumerate(lines, 1):
            if "TST-" not in line:
                continue
            m = MARK.search(line)
            if not m:
                LOG.warning(f"{name}:{number}: a test's id on a line that is no whole mark", type="corpus", subtype="tests")
            elif m.group(1) in marks:
                LOG.warning(f"{name}:{number}: {m.group(1)} is also at {marks[m.group(1)][0]}", type="corpus", subtype="tests")
            else:
                marks[m.group(1)] = (f"{name}:{number}", m.group(2), m.group(3))
    app.env.corpus_test_ids = set(marks)
    lines = ["# The tests", "",
             "*Written at every build from the marks in the tests' own sources, never edited. Each test verifies the "
             "rules its mark names.*", ""]
    for test in sorted(marks):
        where, title, rules = marks[test]
        lines += [f":::{{tst}} {title}", f":id: {test}", f":verifies: {rules}", "", f"`{where}`", ":::", ""]
    text = "\n".join(lines)
    os.makedirs(os.path.join(app.srcdir, GENERATED), exist_ok=True)
    path = os.path.join(app.srcdir, GENERATED, "tests.md")
    old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
    if old != text:  # written only on a change, so the same tests do not make the page be read again
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)


def _required_are_verified(app, env):
    from sphinx_needs.data import SphinxNeedsData
    view = SphinxNeedsData(env).get_needs_view()
    verified = {t for need in view.values() if need["type"] == "tst" for t in need["verifies"]}
    missing = sorted(n["id"] for n in view.values() if n.get("verify") == "required" and n["id"] not in verified)
    if missing:
        LOG.warning(f"{len(missing)} rules must be verified and no test verifies them: {', '.join(missing)}",
                    type="corpus", subtype="verify")


def _consequences_follow(app, env):
    from sphinx_needs.data import SphinxNeedsData
    for need in sorted(SphinxNeedsData(env).get_needs_view().values(), key=lambda n: n["id"]):
        follows = need.get("follows_from") or []
        if need["type"] == "con" and not follows:
            LOG.warning(f"{need['id']} is a consequence that follows from no item", type="corpus", subtype="links")
        if need["type"] != "con" and follows:
            LOG.warning(f"{need['id']} follows from an item and is no consequence", type="corpus", subtype="links")


def _citations_hold(app, env):
    items = _corpus_items(app.srcdir) | getattr(env, "corpus_test_ids", set())
    for name, lines in _tracked(_root(app)):
        for number, line in enumerate(lines, 1):
            for cited in re.findall(r"\b" + ID + r"\b", line):
                if cited not in items:
                    LOG.warning(f"{name}:{number}: {cited} is no item", type="corpus", subtype="citations")
            if OLD_NUMBER.search(line) and not line.startswith(":aliases:"):
                LOG.warning(f"{name}:{number}: a rule cited by its old number, {OLD_NUMBER.search(line).group(0)}: "
                            "cite its name", type="corpus", subtype="citations")


def _items_well_formed(app, env):
    """Read from the sources, since what sphinx-needs drops never reaches its data: every option on one line."""
    for name in sorted(os.listdir(app.srcdir)):
        if not name.endswith(".md"):
            continue
        text = open(os.path.join(app.srcdir, name), encoding="utf-8").read()
        for m in re.finditer(r"^:::\{\w+\}[^\n]*\n(.*?)^:::$", text, re.S | re.M):
            lines = m.group(1).split("\n")
            item = next((line.split()[-1] for line in lines if line.startswith(":id:")), "?")
            for line in lines:
                if not line.strip():
                    break
                if not line.startswith(":"):
                    LOG.warning(f"{name}: {item}: an option continues onto a second line, which sphinx-needs drops: "
                                f"{line.strip()[:60]}", type="corpus", subtype="form")


def setup(app):
    app.connect("builder-inited", _write_tests_page)
    app.connect("env-check-consistency", _required_are_verified)
    app.connect("env-check-consistency", _consequences_follow)
    app.connect("env-check-consistency", _citations_hold)
    app.connect("env-check-consistency", _items_well_formed)
    return {"parallel_read_safe": False, "parallel_write_safe": True}
