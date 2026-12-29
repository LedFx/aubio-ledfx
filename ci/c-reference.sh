#!/bin/sh
# Builds the C reference (Doxygen) into FOLDER/api, for build.yml and pages.yml.
#
# Usage: sh ci/c-reference.sh FOLDER
set -eu
folder=${1:?usage: sh ci/c-reference.sh FOLDER}
# Made absolute here: doxygen runs in doc/.
mkdir -p "$folder"
folder=$(cd "$folder" && pwd)
cd "$(dirname "$0")/.."

# Only on GitHub's runners: this deletes a package source of the machine.
if [ "${GITHUB_ACTIONS:-}" = true ]; then
  # packages.microsoft.com answers 403 at times, failing apt-get update; nothing here installs from it.
  sudo find /etc/apt/sources.list.d -type f -exec grep -q packages.microsoft.com {} \; -print -delete
  sudo apt-get update -q
  sudo apt-get install -y -q --no-install-recommends doxygen
elif ! command -v doxygen > /dev/null; then
  echo "c-reference.sh: doxygen is not installed" >&2
  exit 1
fi

# shellcheck disable=SC1091
AUBIO_VERSION=$(. ./VERSION && echo "$AUBIO_MAJOR_VERSION.$AUBIO_MINOR_VERSION.$AUBIO_PATCH_VERSION$AUBIO_VERSION_STATUS")
export AUBIO_VERSION
cd doc
{ cat web.cfg; echo "OUTPUT_DIRECTORY = \"$folder\""; echo "HTML_OUTPUT = api"; } | doxygen -
