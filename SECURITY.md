# Security policy

## Reporting a vulnerability

Please report vulnerabilities **privately**, not in a public issue. Use GitHub's private vulnerability reporting:
go to the **Security** tab of this repository and choose **Report a vulnerability**.

You will get a reply as soon as the maintainer can, but this is a one-person hobby project, so please be patient.

## Supported versions

SQN is pre-alpha (Phase 4: AI access). Only the newest preview pre-release and the `main` branch get fixes; older previews do not.

SQN sends nothing by itself and has no telemetry and no update check: check the
[releases page](https://github.com/markus-fischbacher/sqn/releases) for a newer version yourself.

AI access (MCP) is **off by default**. When you switch it on, SQN runs a server that listens only on this computer
(`127.0.0.1`) and asks for a token. It opens no connection to the internet. What your AI program reads goes to that
program's provider. Problems with this server are security problems: please report them as described above.
