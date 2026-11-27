#!/usr/bin/env bash
set -euo pipefail

# Directory locations
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
VERSION="27.04"
PKG_NAME="opendatacore"
TARBALL_NAME="${PKG_NAME}-${VERSION}.tar.gz"

echo "=== Building PC/OpenData Core RPM on Azure Linux ==="
echo "Repository Root: $ROOT_DIR"
echo "Package Version: $VERSION"

# Build tree inside Linux filesystem to avoid DrvFs permission issues
RPM_TOPDIR="${HOME}/rpmbuild-${PKG_NAME}"
mkdir -p "$RPM_TOPDIR"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}

# Copy spec file
cp "$SCRIPT_DIR/opendatacore.spec" "$RPM_TOPDIR/SPECS/"

# Create source tarball
echo "Creating source archive $TARBALL_NAME..."
TMP_STAGE="$(mktemp -d /tmp/rpm-stage-XXXXXX)"
mkdir -p "$TMP_STAGE/${PKG_NAME}-${VERSION}"

# Copy sources into clean staging directory
tar -C "$ROOT_DIR" --exclude='./.git' --exclude='./bin' --exclude='./build' --exclude='./dist' -cf - . | \
    tar -C "$TMP_STAGE/${PKG_NAME}-${VERSION}" -xf -

tar -czf "$RPM_TOPDIR/SOURCES/$TARBALL_NAME" -C "$TMP_STAGE" "${PKG_NAME}-${VERSION}"
rm -rf "$TMP_STAGE"

echo "Running rpmbuild..."
rpmbuild -ba \
    --define "_topdir $RPM_TOPDIR" \
    "$RPM_TOPDIR/SPECS/opendatacore.spec"

# Copy resulting RPMs to repository output directories
OUT_DIR="$ROOT_DIR/dist"
LINUX_OUT="$ROOT_DIR/Linux/RPMS"
mkdir -p "$OUT_DIR" "$LINUX_OUT"

echo "Copying generated packages..."
find "$RPM_TOPDIR/RPMS" "$RPM_TOPDIR/SRPMS" -type f -name "*.rpm" -exec cp -v {} "$OUT_DIR/" \;
find "$RPM_TOPDIR/RPMS" "$RPM_TOPDIR/SRPMS" -type f -name "*.rpm" -exec cp -v {} "$LINUX_OUT/" \;

echo "=== RPM Build Complete ==="
ls -lh "$OUT_DIR"/*.rpm
