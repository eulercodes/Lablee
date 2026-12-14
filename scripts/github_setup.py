#!/usr/bin/env python3
"""Create the GitHub planning structure (labels, milestones, issues) from docs/ROADMAP.md and .github/planning/.

docs/ROADMAP.md is the single source of truth for tasks and versions. This script only reads it and the three JSON files
next to it; it never edits the roadmap. It is idempotent: labels are updated, milestones and issues are matched by title
and skipped when they exist.

  scripts/github_setup.py --check                 validate the plan offline (used by ctest)
  scripts/github_setup.py --preview plan.md       write every issue to a markdown file for review
  scripts/github_setup.py --dry-run --all         show what would be created
  scripts/github_setup.py --all                   create labels, milestones and issues (needs `gh auth login`)
  scripts/github_setup.py --issues --repo OWNER/NAME
"""
import argparse
import json
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLAN = ROOT / ".github" / "planning"
ROADMAP = ROOT / "docs" / "ROADMAP.md"

HARDENING_MS = "0.1.x hardening"
EXTENDED_MS = "Extended roadmap (0.8.0+)"

DOD = """## A task counts as supported only when all of these exist
- [ ] Annotation UI: tools, shortcuts, selection and editing, theme-aware
- [ ] Data model and persistence: sidecar schema, version migration from older projects
- [ ] Validation: new checks in the validator, safe automatic fixes where possible
- [ ] Project workflow: task selector, class or label management, filters and statistics
- [ ] Import and export: the formats listed in docs/ROADMAP.md, round-trip tested
- [ ] Tests: round trips, GUI smoke test, scale test where relevant, UX audit green in light and dark
- [ ] Docs: README section, CHANGELOG entry, screenshots

## Release
- [ ] Version bumped in CMakeLists.txt, metainfo and CITATION.cff, tag `v{version}`
"""


def parse_roadmap():
    rows, notes = [], {}
    group = ""
    in_core = False
    for line in ROADMAP.read_text(encoding="utf-8").splitlines():
        if line.startswith("### "):
            in_core = "Core roadmap" in line
        if line.startswith("#### "):
            group = line[5:].strip()
            in_core = False
        m = re.match(r"^\|\s*([^|]+?)\s*\|\s*`(\d+\.\d+\.\d+)`\s*\|\s*([^|]*?)\s*\|\s*([^|]*?)\s*\|\s*$", line)
        if m and m.group(1) != "Task":
            rows.append({"task": m.group(1), "version": m.group(2), "data": m.group(3), "scope": m.group(4),
                         "group": "Core roadmap" if in_core else group})
        n = re.match(r"^- \*\*`(\d+\.\d+\.\d+)`(?: to `(\d+\.\d+\.\d+)`)? - ([^*]+?):?\*\*\s*(.*)$", line)
        if n:
            notes[(n.group(1), n.group(2) or n.group(1))] = (n.group(3).strip(), n.group(4).strip())
    return rows, notes


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def note_for(version, notes):
    for (lo, hi), (title, text) in notes.items():
        if vkey(lo) <= vkey(version) <= vkey(hi):
            return title, text
    return "", ""


def build_plan():
    rows, notes = parse_roadmap()
    labels = json.loads((PLAN / "labels.json").read_text())
    milestones = json.loads((PLAN / "milestones.json").read_text())
    issues = []

    for h in json.loads((PLAN / "hardening.json").read_text()):
        issues.append({"title": h["title"], "labels": h["labels"], "milestone": HARDENING_MS, "body": h["body"]})

    core = [r for r in rows if r["group"] == "Core roadmap"]
    for r in sorted(core, key=lambda r: vkey(r["version"])):
        ms = f'{r["version"]} {r["task"]}'
        milestones.append({"title": ms, "description": f'Roadmap task: {r["task"]}. See docs/ROADMAP.md.'})
        title, text = note_for(r["version"], notes)
        body = (f'## Goal\n{r["task"]}.\n\n**Planned version:** `{r["version"]}`  \n**Data and annotation required:** {r["data"]}  \n'
                f'**Roadmap status:** {r["scope"]}\n\n## Scope\n{text}\n\n' + DOD.format(version=r["version"]) +
                '\nSource: docs/ROADMAP.md (section 2.2 and the version notes).')
        issues.append({"title": f'{r["version"]}: {r["task"]}', "labels": ["roadmap", "roadmap: core", "area: core"],
                       "milestone": ms, "body": body})

    groups = {}
    for r in rows:
        if r["group"] != "Core roadmap":
            groups.setdefault(r["group"], []).append(r)
    for g, rs in groups.items():
        rs = sorted(rs, key=lambda r: vkey(r["version"]))
        lo, hi = rs[0]["version"], rs[-1]["version"]
        _, text = note_for(lo, notes)
        tasks = "\n".join(f'- [ ] `{r["version"]}` **{r["task"]}**: {r["data"]}' for r in rs)
        body = (f'## Group\n{g}, versions `{lo}` to `{hi}`.\n\n## Direction\n{text}\n\n## Tasks\n{tasks}\n\n'
                'When the previous task line is finished, split each task into its own issue and milestone using the '
                'template below, then tick it here.\n\n' + DOD.format(version="x.y.z") + '\nSource: docs/ROADMAP.md (section 2.3).')
        issues.append({"title": f"Epic: {g} ({lo} to {hi})", "labels": ["roadmap", "roadmap: extended"],
                       "milestone": EXTENDED_MS, "body": body})
    return rows, labels, milestones, issues


def check_github_yaml(errors):
    """Catch the mistakes GitHub only reports after a push: `labels: [area: ci]` is a mapping, not a string."""
    gh = ROOT / ".github"
    for f in list(gh.glob("*.yml")) + list(gh.glob("workflows/*.yml")) + list(gh.glob("ISSUE_TEMPLATE/*.yml")):
        text = f.read_text(encoding="utf-8")
        if re.search(r"labels:\s*\[[^\]\"']*:\s[^\]]*\]", text):
            errors.append(f"{f.relative_to(ROOT)}: a label containing ': ' must be quoted")
        try:
            import yaml
        except ImportError:
            continue
        try:
            doc = yaml.safe_load(text)
        except yaml.YAMLError as e:
            errors.append(f"{f.relative_to(ROOT)}: invalid YAML: {e}")
            continue
        if f.name == "dependabot.yml":
            for u in doc.get("updates", []):
                for l in u.get("labels", []):
                    if not isinstance(l, str):
                        errors.append(f"{f.relative_to(ROOT)}: label {l!r} is not a string")


def check():
    rows, labels, milestones, issues = build_plan()
    errors = []
    check_github_yaml(errors)
    names = {l["name"] for l in labels}
    ms = {m["title"] for m in milestones}
    if len(ms) != len(milestones):
        errors.append("duplicate milestone titles")
    titles = [i["title"] for i in issues]
    if len(set(titles)) != len(titles):
        errors.append("duplicate issue titles")
    for i in issues:
        for l in i["labels"]:
            if l not in names:
                errors.append(f'{i["title"]}: unknown label {l}')
        if i["milestone"] not in ms:
            errors.append(f'{i["title"]}: unknown milestone {i["milestone"]}')
        if len(i["body"]) < 60:
            errors.append(f'{i["title"]}: body too short')
        if "\u2014" in i["body"] or "\u2014" in i["title"]:
            errors.append(f'{i["title"]}: contains an em dash')
    versions = sorted((r["version"] for r in rows), key=vkey)
    expect = [f"0.{n}.0" for n in range(2, 39)]
    if versions != expect:
        errors.append(f"roadmap versions are not 0.2.0 to 0.38.0 without gaps: {versions[:3]}...{versions[-3:]} ({len(versions)})")
    for r in rows:
        if not note_for(r["version"], parse_roadmap()[1])[1]:
            errors.append(f'{r["version"]} {r["task"]}: no version note found')
    for e in errors:
        print("ERROR", e)
    print(f"plan: {len(labels)} labels, {len(milestones)} milestones, {len(issues)} issues, {len(rows)} roadmap tasks" + (" OK" if not errors else " FAILED"))
    return 1 if errors else 0


class Gh:
    def __init__(self, repo, dry):
        self.repo, self.dry = repo, dry

    def run(self, args, stdin=None, mutate=True):
        cmd = ["gh"] + args
        if self.dry and mutate:
            print("DRY", " ".join(cmd[:8]), "..." if len(cmd) > 8 else "")
            return ""
        res = subprocess.run(cmd, input=stdin, capture_output=True, text=True)
        if res.returncode != 0:
            raise SystemExit(f"gh failed: {' '.join(cmd[:6])}\n{res.stderr}")
        return res.stdout

    def existing_milestones(self):
        if self.dry:
            return set()
        out = self.run(["api", "--paginate", f"repos/{self.repo}/milestones?state=all&per_page=100", "--jq", ".[].title"], mutate=False)
        return set(out.split("\n")) - {""}

    def existing_issues(self):
        if self.dry:
            return set()
        out = self.run(["issue", "list", "--repo", self.repo, "--state", "all", "--limit", "2000", "--json", "title", "--jq", ".[].title"], mutate=False)
        return set(out.split("\n")) - {""}


def apply(args):
    rows, labels, milestones, issues = build_plan()
    repo = args.repo or subprocess.run(["gh", "repo", "view", "--json", "nameWithOwner", "--jq", ".nameWithOwner"], capture_output=True, text=True).stdout.strip()
    if not repo:
        raise SystemExit("Cannot determine the repository. Pass --repo OWNER/NAME or run inside a clone.")
    gh = Gh(repo, args.dry_run)
    do_all = args.all or not (args.labels or args.milestones or args.issues)
    if do_all or args.labels:
        for l in labels:
            gh.run(["label", "create", l["name"], "--repo", repo, "--color", l["color"], "--description", l["description"], "--force"])
        print(f"labels: {len(labels)} created or updated")
    if do_all or args.milestones:
        have = gh.existing_milestones()
        made = 0
        for m in milestones:
            if m["title"] in have:
                continue
            gh.run(["api", f"repos/{repo}/milestones", "-f", f'title={m["title"]}', "-f", f'description={m["description"]}'])
            made += 1
        print(f"milestones: {made} created, {len(milestones) - made} already existed")
    if do_all or args.issues:
        have = gh.existing_issues()
        made = 0
        for i in issues:
            if i["title"] in have:
                continue
            gh.run(["issue", "create", "--repo", repo, "--title", i["title"], "--label", ",".join(i["labels"]), "--milestone", i["milestone"], "--body-file", "-"], stdin=i["body"])
            made += 1
            if not args.dry_run:
                time.sleep(0.6)  # stay well under the secondary rate limit
        print(f"issues: {made} created, {len(issues) - made} already existed")


def preview(path):
    rows, labels, milestones, issues = build_plan()
    out = ["# Planned GitHub structure", "", f"{len(labels)} labels, {len(milestones)} milestones, {len(issues)} issues", ""]
    out += ["## Milestones", ""] + [f'- **{m["title"]}**: {m["description"]}' for m in milestones] + [""]
    for i in issues:
        out += [f'## {i["title"]}', "", f'*Milestone:* {i["milestone"]}  \n*Labels:* {", ".join(i["labels"])}', "", i["body"], ""]
    Path(path).write_text("\n".join(out), encoding="utf-8")
    print(f"wrote {path}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--repo")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--preview")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--labels", action="store_true")
    ap.add_argument("--milestones", action="store_true")
    ap.add_argument("--issues", action="store_true")
    a = ap.parse_args()
    if a.check:
        sys.exit(check())
    if a.preview:
        preview(a.preview)
        sys.exit(0)
    apply(a)
