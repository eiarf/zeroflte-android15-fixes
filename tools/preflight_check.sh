#!/bin/bash
# Preflight statis Phase 0 [R15] — jalan di Linux/server nanti, bukan di HP.
set -u; fail=0
for f in CHECKPOINT.md BUILD_HANDOFF.md manifest/project-manifest.yaml audit/AUDIT_PLAN.md; do
  [ -f "$f" ] || { echo "MISSING $f"; fail=1; }
done
grep -rIl $'\r' --include='*.sh' --include='*.md' --include='*.yaml' --include='*.xml' . | grep . && { echo "CRLF found"; fail=1; }
python3 -c "import xml.etree.ElementTree as ET; ET.parse('manifest/local_manifests/zeroflte-magicos8.xml')" || fail=1
echo "preflight exit=$fail (NOT_READY tetap sampai audit donor/base selesai)"
exit $fail
