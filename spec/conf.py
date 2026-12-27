# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""The specification as one Sphinx project: MyST Markdown, sphinx-needs items.

Built from the repository's root by `tools/spec-build` (sphinx-build -W: any warning fails it).
Two documents, `firmware.md` (the X1) and `app.md` (the phone), each a list of rules and of what follows from them. A rule is an item: an id that is
its name, a title, a status and the text. The tests are items too, written at every build from the marks in the tests'
own sources (spec/_ext/corpus.py), which also checks that every rule named anywhere in the repository exists.
"""
import os
import sys

project = "MeshTracker X1 logger"
root_doc = "index"
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "_ext"))
extensions = ["myst_parser", "sphinx_needs", "corpus"]

# The item kinds. The prefix names the kind; the name after it is the item's own (`_` between words). A kind is added
# when the corpus needs it.
needs_types = [
    {"directive": "rul", "title": "Rule", "prefix": "RUL-", "color": "#D9E4C8", "style": "node"},
    # what follows from rules, from the hardware or from the coding, and is no rule: nothing keeps it, and nothing can break it alone
    {"directive": "con", "title": "Consequence", "prefix": "CON-", "color": "#F0E6D2", "style": "node"},
    # the tests, from their marks
    {"directive": "tst", "title": "Test", "prefix": "TST-", "color": "#EDEDED", "style": "node"},
]
# Why one item names another, typed by meaning; declared once, and sphinx-needs shows its other end.
needs_links = {
    "verifies": {"outgoing": "verifies", "incoming": "verified by"},  # a test -> the rule it checks holds
    "follows_from": {"outgoing": "follows from", "incoming": "has as consequence"},  # a consequence -> the rules it follows from
}
needs_id_regex = r"^(RUL|CON|TST)-[a-z0-9_]+$"
needs_id_required = True
needs_fields = {
    # ruled (by the owner) · seed (converted from the numbered rules, not yet ruled) · retired (the id is kept)
    "status": {"nullable": True, "schema": {"type": "string", "enum": ["ruled", "seed", "retired"]}},
    # required: a test must verify it (the build fails otherwise) · device: only a check on an X1 or a phone shows it ·
    # incidental: exercised, not asserted · none: no test; `omit_reason` says why. Unset: not yet decided.
    "verify": {"nullable": True, "schema": {"type": "string", "enum": ["required", "device", "incidental", "none"]}},
    "omit_reason": {"nullable": True},
    # the number the rule had before it had a name (XL-…, XP-…)
    "aliases": {"nullable": True},
}
needs_build_json = True

source_suffix = {".md": "markdown"}
myst_enable_extensions = ["colon_fence"]
myst_heading_anchors = 3

include_patterns = ["index.md", "firmware.md", "app.md", "_generated/*.md"]
exclude_patterns = ["_build", ".venv"]

html_theme = "alabaster"
html_last_updated_fmt = None  # no build time in the output: the same corpus renders the same bytes
