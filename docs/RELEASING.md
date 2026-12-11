# Releasing Lablee

Releases are built by `.github/workflows/release.yml` and published as GitHub Releases. Pushing a tag that starts with `v` runs the whole pipeline.

## One-time repository setup

1. **About box**: on the repository home page click the gear next to "About". Set the description, website (optional) and topics, and untick "Packages" if you do not publish any (see below).
2. **Social preview**: Settings > General > Social preview > Edit > Upload an image. Use `docs/images/social-preview.png` (1280x640, under 1 MB).
3. **Private vulnerability reporting**: Settings > Advanced Security (or Code security) > Private vulnerability reporting > Enable.
4. **Actions permissions**: Settings > Actions > General > Workflow permissions. The release job declares `contents: write` itself; if your organization restricts it, allow read and write.
5. **Branch protection** (optional): require the `test` job to pass before merging to `main`.

## Versioning

Patch releases (`0.1.N`) are for fixes, UX, accessibility, docs, packaging and verification. A minor release (`0.N.0`) delivers one task from [ROADMAP.md](ROADMAP.md) and only when its checklist is complete. Details and the issue and milestone layout are in [PLANNING.md](PLANNING.md).

## Cutting a release

1. Update the version in four places (`packaging/windows/lablee.rc` too): `project(Lablee VERSION x.y.z ...)` in `CMakeLists.txt`, the `<release>` entry in `packaging/linux/io.lablee.Lablee.metainfo.xml`, and `version` in `CITATION.cff`.
2. Move the "Unreleased" entries in `CHANGELOG.md` under a new `[x.y.z] - date` heading.
3. Commit and push to `main`, and wait for the build workflow to go green.
4. Tag and push:

   ```
   git tag -a v0.1.0 -m "Lablee 0.1.0"
   git push origin v0.1.0
   ```

5. The workflow builds the AppImages (x86_64, aarch64), the Windows zip and the macOS dmg, then the `release` job creates the GitHub Release and attaches them. Edit the release notes on GitHub (paste the changelog section) and tick "Set as the latest release". Mark it as a pre-release while the Windows and macOS builds are unproven.

To release by hand instead: Releases > Draft a new release > choose or create the tag > attach the files from `dist/` > Publish.

## Packages

GitHub "Packages" hosts registries (container images on ghcr.io, npm, NuGet, Maven, RubyGems). A desktop app's installers belong in Releases, so the Packages sidebar will stay empty unless you publish something there, for example a build-environment container. Hide the section in the About gear menu to keep the page tidy.

## Checksums (recommended)

Releases are unsigned. Publish SHA-256 sums so users can verify downloads:

```
cd dist && sha256sum Lablee-* > SHA256SUMS.txt
```

Attach `SHA256SUMS.txt` to the release.
