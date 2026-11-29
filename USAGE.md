# SoraXHook

An independent Zygisk module that replaces String-returning telephony getters in
`com.twitter.android` and its `:subprocess` processes. It does not require
LSPosed. The package's app-data directory is also checked before loading the hook
engine. System server and unrelated apps unload the module.

Covered getters:

- `android.telephony.TelephonyManager.getNetworkCountryIso()`
- `android.telephony.TelephonyManager.getNetworkCountryIso(int)` (API 30+)
- `android.telephony.TelephonyManager.getSimCountryIso()`
- with `spoof_carrier: true`: `getNetworkOperator()`, `getSimOperator()`,
  `getNetworkOperatorName()`, `getSimOperatorName()`

## Configuration

`/sdcard/Documents/MinamotoDev/SoraXHook/config.yaml`

```yaml
network_country_iso: us
sim_country_iso: us
spoof_carrier: true
# carrier_mcc: 310
# carrier_mnc: 260
# carrier_name: T-Mobile
```

The root companion reads the configuration on each target process start. The
default network country is `us`; `sim_country_iso` defaults to the network
country. `spoof_carrier` defaults to `true`. Missing, unreadable, oversized
(>4096 bytes) or malformed configuration falls back to the defaults. ASCII
uppercase country values are normalized.

The supported YAML schema is a flat set of scalar keys:

- `network_country_iso`: two ASCII letters.
- `sim_country_iso`: two ASCII letters; optional.
- `spoof_carrier`: `true` or `false`; optional.
- `carrier_mcc`: exactly three digits; optional.
- `carrier_mnc`: two or three digits; optional.
- `carrier_name`: 1-64 printable ASCII characters; optional.

Unknown or duplicate keys and unsupported YAML constructs are rejected. This is
not a general YAML parser. `carrier_mcc` and `carrier_mnc` must be set together;
`carrier_name` requires both.

With `spoof_carrier: true` and no explicit carrier override, the module uses one
representative carrier per country from `native/carrier_table.hpp`. Countries
without a table entry still get the ISO overrides; their operator getters are
left untouched and a log line explains why. Explicit `carrier_mcc` /
`carrier_mnc` apply to both network and SIM operator getters; `carrier_name`
defaults to `Mobile` when omitted.

These hooks are process-wide inside X: ads, analytics and any other caller of the
same getters also see the configured values. Set `spoof_carrier: false` to leave
the carrier getters untouched.

The installer creates the default config when storage is available; the boot
script retries for up to five minutes while waiting for storage. Shared-storage
fallback paths refer to the primary Android user's directory (`/data/media/0`).
Restart all X processes after configuration changes; settings are not
live-reloaded.

## Build

Prerequisites: Python 3.11+, Git, JDK 17+, Android NDK r29 (29.0.14206865), Android
Build Tools 36.0.0, CMake 3.31.6 and Ninja 1.12+. Android 27 is the build minimum.
The first native configuration downloads pinned LSPlant, Dobby and XZ Embedded source revisions.

```powershell
python scripts/build.py --ndk C:/Android/Sdk/ndk/29.0.14206865 --build-tools C:/Android/Sdk/build-tools/36.0.0 --java-home 'C:/Program Files/Android/Android Studio/jbr' --cmake C:/Android/Sdk/cmake/3.31.6/bin/cmake.exe --ninja C:/Android/Sdk/cmake/3.31.6/bin/ninja.exe
```

Output: `dist/SoraXHook-0.2.0.zip` and SHA256 checksum. Default architecture is
`arm64-v8a`; pass `--abis arm64-v8a x86_64` to also build x86_64.
Install through a Zygisk-compatible root manager, enable Zygisk Next, and reboot
when ready. `adb logcat -s SoraXHook LSPlant` shows initialization diagnostics.
Each installed getter records a self-check line such as
`Self-check getSimCountryIso() -> us: PASS` after hook installation.

The ART resolver reads `.dynsym`, `.symtab`, and the XZ-compressed mini ELF in
`.gnu_debugdata`. XZ dictionary and decompressed output are each limited to 64 MiB.

## Validation boundaries

Hook installation and the in-process API self-check passed on Android 17 /
NothingOS 5.0 / Zygisk Next 1.5.2 for 0.2.0 (all seven getters). Other device
configurations have not been tested.

App callers that already inlined a getter may bypass its hook; this module does
not globally deoptimize X. Hooking the slot-indexed `getNetworkCountryIso(int)`
overload covers callers that reach it instead of the no-argument method, but a
fully inlined call chain can still skip both. The self-check exercises the method
entry point, not X's own call path; verify the reported values from X's traffic or
the account panel if a caller is suspected of inlining.

Cell identity, system properties and the telephone service remain outside the
hook scope. The carrier table is a representative set, not a complete MCC/MNC
database; use `carrier_mcc` / `carrier_mnc` for an exact carrier.

## License

GPL-3.0-or-later for SoraXHook. Third-party components retain their own licenses;
see THIRD_PARTY_NOTICES.md and licenses/. Keep corresponding source available
when distributing compiled packages.
