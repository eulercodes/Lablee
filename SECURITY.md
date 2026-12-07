# Security Policy

## Supported versions

Security fixes go into the latest release. Please update before reporting.

## Reporting a vulnerability

Do not open a public issue. Use GitHub's private reporting: open the repository's **Security** tab and choose **Report a vulnerability**. If that is unavailable, email the maintainer, Ehsan Asgharzadeh, at ehsanasgharzadeh.asg@gmail.com. Do not put exploit details in a public issue.

Please include the version, your OS, what you did, and what happened. A minimal file that triggers the problem helps. You can expect an acknowledgement within a few days and a fix or a plan after that. Credit is given if you want it.

## Things worth knowing

Lablee opens files you choose and, if you configure it, runs programs and network calls on your behalf:

- **Teacher model profiles run commands.** A local profile executes the command and setup lines you write, inside the venv you point to, without a shell. Only import or share profiles you have read. Profiles are stored in your Lablee settings file.
- **API keys.** Write secrets as `${ENV_NAME}` so they are read from the environment at run time and never stored. A literal key is saved in plain text in the settings file, and the profile dialog warns about it.
- **Untrusted images and label files** are parsed by Qt's image plugins and Lablee's format readers. Report crashes or hangs on malformed input as bugs, and as vulnerabilities if they look exploitable.
- **Remote endpoints** receive your images. Use HTTPS endpoints you trust.
- **Releases are unsigned.** Windows and macOS will warn on first run. Download only from the official Releases page and compare checksums if you need assurance.
