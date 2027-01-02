#!/bin/sh
set -eu
: "${VEYRA_VKM_PRIVATE_KEY:?set the path of the signing key}"
test "$#" -gt 0 || exit 2
for image do
    openssl pkeyutl -sign -rawin -inkey "$VEYRA_VKM_PRIVATE_KEY" -in "$image" -out "$image.sig"
done
