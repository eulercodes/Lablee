# Planning and process

How Lablee's roadmap, versions and GitHub project fit together.

## Sources of truth

| What | Where |
|---|---|
| Tasks, versions, formats, principles | [docs/ROADMAP.md](ROADMAP.md) |
| Backlog for the shipped `0.1.x` line | `.github/planning/hardening.json` |
| Labels and milestones | `.github/planning/labels.json`, `milestones.json` |
| What changed per release | [CHANGELOG.md](../CHANGELOG.md) |
| How to publish | [RELEASING.md](RELEASING.md) |

GitHub issues, milestones and labels are generated from these files by `scripts/github_setup.py`. Edit the files, not the generated issues, when the plan itself changes, then run the script again (it skips what already exists).

```
python3 scripts/github_setup.py --check                # validate the plan offline (also a ctest)
python3 scripts/github_setup.py --preview plan.md      # read every issue before creating anything
python3 scripts/github_setup.py --dry-run --all        # show the gh commands
gh auth login && python3 scripts/github_setup.py --all # create labels, milestones, issues
```

## Versions

| Change | Version | Examples |
|---|---|---|
| Fix, UX polish, accessibility, docs, packaging, verification, small additions to an existing task | patch `0.1.N` | the UX audit release, Windows verification, reorder classes |
| One roadmap task, in roadmap order | minor `0.N.0` | `0.2.0` Image Classification, `0.3.0` Semantic Segmentation |
| Change to the saved data that older versions cannot read | minor, with a migration and a test | new sidecar schema |

Rules:
- A task is **supported** only when its annotation UI, data model, validation, project workflow, import/export, tests and docs all exist (the checklist in every roadmap issue). Until then it stays in the roadmap, not in a task selector.
- Every release gets a CHANGELOG section, a tag `vX.Y.Z`, and the three version fields updated together: `CMakeLists.txt`, `packaging/linux/io.lablee.Lablee.metainfo.xml`, `CITATION.cff` (and `packaging/windows/lablee.rc`).
- Do not move a published tag. Fix forward with the next patch.

## GitHub structure

**Milestones**
- `0.1.x hardening`: patch releases that close gaps in the shipped feature set.
- `0.2.0 Image Classification` ... `0.7.0 3D Object Detection (Point Clouds)`: one milestone per core roadmap task.
- `Extended roadmap (0.8.0+)`: one epic issue per task group (0.8.0 to 0.38.0). When a group is next, split its epic into one issue and milestone per task with the same template.

**Labels** (`.github/planning/labels.json`)
- Kind: `roadmap`, `roadmap: core`, `roadmap: extended`, `hardening`, `bug`, `enhancement`, `ux`, `accessibility`, `docs`, `tests`
- Area: `area: ui | core | formats | validation | augmentation | teacher-models | packaging | ci`
- Platform: `platform: linux | windows | macos`
- Priority: `priority: p0` (blocks users or a release), `p1`, `p2`
- Flow: `needs-triage`, `blocked`, `good first issue`, `help wanted`

**Project board** (GitHub Projects, board layout, one for the repo)
- Status column: Backlog, Ready, In progress, In review, Done. Enable the built-in workflows "Item closed: Done" and "Auto-add to project" with the filter `is:issue,pr repo:eulercodes/Lablee`.
- Fields: Milestone, Priority, Area (labels show through automatically).
- Add existing issues in one go: `gh issue list --limit 300 --json url -q '.[].url' | xargs -n1 gh project item-add <project-number> --owner eulercodes --url`
- Needs `gh auth refresh -s project`.

**Issues** use the forms in `.github/ISSUE_TEMPLATE/`: bug report, feature request, and roadmap task. Security reports never go in issues (see SECURITY.md).

## Working on a change

1. Pick an issue from the milestone being worked on and move it to In progress.
2. Branch from `main`: `fix/<short-name>`, `ux/<short-name>`, or `feature/<version>-<task>`.
3. Make the change with tests. UI changes must keep the UX audit green (below) and include light and dark screenshots.
4. Open a pull request with the template; CI builds Linux, Windows and macOS and runs the test suites. Squash merge.
5. For a release: update CHANGELOG, the version fields, tag, and let the workflow publish (see RELEASING.md).

## Definition of done

For any change: builds on all three platforms, `ctest` passes, CHANGELOG updated, docs updated when behavior changes.

For a roadmap task: every box in the roadmap issue checklist is ticked (UI, data model, validation, project workflow, import/export, tests, docs) and the UX audit passes in light and dark.

## The UX audit

`tests/ux_audit.cpp` renders the main window and every dialog in light and dark and measures real pixels, so style sheet and palette interplay is covered:

- text contrast per widget, palette role pairs, toolbar icon contrast (also after switching theme at runtime)
- empty checkbox and radio indicators (3:1) in forms and in table rows
- clipped or squeezed widgets, widgets outside their parent, hard-coded style sheets
- keyboard focus must change how a control looks
- dialogs must fit the screen, and have a minimum size that fits a 1280x680 work area, also at 130% font size
- the Augment table must not scroll sideways at its intended size
- windows that are already open must follow a runtime theme switch

```
QT_QPA_PLATFORM=offscreen ./build/ux_audit                         # errors fail, warnings print
LABLEE_SHOT_DIR=/tmp/ux QT_QPA_PLATFORM=offscreen ./build/ux_audit # also writes every rendering for a walkthrough
LABLEE_AUDIT_FONT="DejaVu Sans" ./build/ux_audit                   # try another default font
```

What it cannot judge: layout taste, wording, and real hardware behavior (HiDPI, screen readers). Those stay manual; see the `ux` and `accessibility` issues.
