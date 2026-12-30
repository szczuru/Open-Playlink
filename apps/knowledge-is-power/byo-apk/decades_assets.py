#!/usr/bin/env python3
"""BYO-APK dla „Wiedza to Potęga: Dekady”. Polecenia i zasady jak w kip_assets.py."""
import sys

import editions
import kip_assets

kip_assets.EDITION = editions.DECADES
build = kip_assets.build

if __name__ == "__main__":
    sys.exit(kip_assets.main())
