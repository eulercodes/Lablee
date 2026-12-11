## What and why

<!-- What does this change, and why is it needed? Link the issue: Fixes #123 -->

## How it was tested

<!-- Commands run, platforms tried. -->

## Checklist

- [ ] `QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure` passes (includes the UX audit)
- [ ] New behavior has a test
- [ ] `CHANGELOG.md` updated under Unreleased
- [ ] README or docs updated if user-visible

### UI changes
- [ ] Screenshots in both light and dark themes
- [ ] No hard-coded colors or widget style sheets (use theme tokens and `role` properties)
- [ ] Looked at it at a small window size and with larger text

### Roadmap task or version change
- [ ] Every item of the roadmap issue checklist is ticked
- [ ] Version fields updated together (`CMakeLists.txt`, metainfo, `CITATION.cff`, `lablee.rc`)
