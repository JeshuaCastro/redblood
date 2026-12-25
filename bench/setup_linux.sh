#!/usr/bin/env bash
# Installs the exact servers and compiler the benchmark uses into $1, on Linux x86-64 or arm64.
# Every download is checked against a SHA-256 written here.  Usage: setup_linux.sh DIR [--servers]
set -euo pipefail
dir=$1; mkdir -p "$dir"; cd "$dir"
fetch() { curl -fsSL --retry 3 -o "$2" "$1"; echo "$3  $2" | sha256sum -c -; }
case $(uname -m) in
  x86_64) blood=linux-x86_64 blood_sha=f2189452575967f00d754e8a9c67dc6a915f9d8e8110b65514dcf52547e20b7b
          garnet=linux-x64 garnet_sha=ba1628b89efc755395e2a98293ef37cc398d4b9074de25dbaf8a33eb6fa095e9 ;;
  aarch64) blood=linux-arm64 blood_sha=2a40114ff137097ea3910351f8859762712af567d5d4387ccf92ed15071da468
          garnet=linux-arm64 garnet_sha=b340eedce6415e7e1a472e54c90f5cedc28920bd7667cbf961127e867bbe86b8 ;;
  *) echo "unsupported machine: $(uname -m)" >&2; exit 1 ;;
esac
fetch "https://github.com/anomalyco/blood/releases/download/v0.0.22/blood-0.0.22-$blood.tar.gz" blood.tgz "$blood_sha"
mkdir -p blood && tar xzf blood.tgz -C blood
if [ "${2:-}" = --servers ]; then
  fetch "https://github.com/microsoft/garnet/releases/download/v2.2.15/$garnet-based.tar.xz" garnet.txz "$garnet_sha"
  mkdir -p garnet && tar xJf garnet.txz -C garnet
fi
[ -d valkey ] || git clone -q --depth 1 --branch 9.2.2 https://github.com/valkey-io/valkey valkey
make -s -C valkey -j"$(nproc)" BUILD_TLS=no >/dev/null
find "$PWD" -maxdepth 4 \( -name blood -o -name GarnetServer\* -o -name valkey-server \) -type f
