# Sourced by the build scripts: reads the build number and versions from src/Global.h.
G=${ROOT:?}/src/Global.h
BUILD=$(sed -n 's/^const int BLOBBY_BUILD = \([0-9]*\);/\1/p' "$G")
STABLE_VERSION=$(sed -n 's/^const char STABLE_VERSION\[\] = "\(.*\)";/\1/p' "$G")
NIGHTLY_VERSION=$(sed -n 's/^const char NIGHTLY_VERSION\[\] = "\(.*\)";/\1/p' "$G")
