#!/usr/bin/env python3
"""Dump package/version/permissions/XR-related manifest entries from an APK."""
import sys
import logging
from androguard.core.apk import APK

logging.disable(logging.CRITICAL)


def main(path: str) -> None:
    a = APK(path)
    print("path:", path)
    print("package:", a.get_package())
    print("version:", a.get_androidversion_name(), a.get_androidversion_code())
    print("app_name:", a.get_app_name())
    print("min_sdk:", a.get_min_sdk_version(), "target_sdk:", a.get_target_sdk_version())
    print("permissions:", a.get_permissions())
    print("activities:", a.get_activities())
    print("main:", a.get_main_activity())
    print("--- manifest ---")
    for el in a.get_android_manifest_xml().iter():
        tag = el.tag.split("}")[-1]
        if tag in {
            "manifest", "application", "activity", "service", "receiver", "provider",
            "uses-feature", "uses-permission", "meta-data", "intent-filter", "action",
            "category", "uses-sdk", "supports-screens", "queries", "uses-native-library",
        }:
            attrs = {k.split("}")[-1]: v for k, v in el.attrib.items()}
            print(tag, attrs)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)
    main(sys.argv[1])
