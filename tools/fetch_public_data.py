#!/usr/bin/env python3
"""Fetch the organizer-published /share/data.tar.gz over the provided SSH account."""

from __future__ import annotations

import argparse
import asyncio
import os
from pathlib import Path

import asyncssh


ROOT = Path(__file__).resolve().parents[1]


async def fetch(host: str, username: str, password: str, output: Path,
                known_hosts: Path) -> None:
    if not known_hosts.is_file():
        raise ValueError(f"known-hosts file does not exist: {known_hosts}")
    output.parent.mkdir(parents=True, exist_ok=True)
    async with asyncssh.connect(
        host, username=username, password=password, known_hosts=str(known_hosts)
    ) as connection:
        async with connection.start_sftp_client() as sftp:
            await sftp.get("/share/data.tar.gz", str(output))
    print(f"downloaded {output.relative_to(ROOT)} ({output.stat().st_size} bytes)")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="8.153.76.120")
    parser.add_argument("--username", default="Ubiquant319")
    parser.add_argument("--password", default=os.environ.get("GOLDRUSH_SSH_PASSWORD"),
                        help=argparse.SUPPRESS)
    parser.add_argument("--known-hosts", type=Path, required=True,
                        help="OpenSSH known_hosts file containing the server host key")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "opponent_games" / "public" / "data.tar.gz")
    args = parser.parse_args()
    if not args.password:
        parser.error("set GOLDRUSH_SSH_PASSWORD or pass --password")
    asyncio.run(fetch(args.host, args.username, args.password, args.output.resolve(),
                      args.known_hosts.resolve()))


if __name__ == "__main__":
    main()
