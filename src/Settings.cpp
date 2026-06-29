// =============================================================================
// Settings.cpp — the SOLE owner of NVS / Preferences (§6.1).
//
// Every other module reads/writes persisted state through these typed
// getters/setters; this is the only translation unit that touches Preferences.
//
// Robustness contract: on ANY NVS error (namespace open failure, missing key,
// out-of-space write) the getters fall back to the caller-supplied compiled
// default and the object drops into "defaults-only" mode — never garbage,
// never a crash. begin() also seeds / migrates the schema version so a future
// layout change can detect an old store.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "Settings.h"
#include "config.h"
#include <Arduino.h>

void Settings::begin() {
  // Open the "kvb" namespace read/write. A false return means NVS is not
  // usable (unformatted/corrupt partition, no free handles, …) — stay in
  // defaults-only mode so every getter just echoes its default.
  ready_ = prefs_.begin(NAMESPACE, /*readOnly=*/false);
  if (!ready_) {
    Serial.println("[Settings] NVS open failed -> defaults-only mode");
    return;
  }

  // Validate / seed the schema version. A fresh NVS store has no "schema" key
  // (getUShort returns our 0 default); write the current version so a later
  // build can detect and migrate an older one. v1 has nothing to migrate.
  const uint16_t stored = prefs_.getUShort(KEY_SCHEMA, 0);
  if (stored != SCHEMA_VERSION) {
    // Covers both first boot (stored == 0) and a future downgrade/upgrade.
    // No field migration exists at v1, so we simply stamp the current version.
    prefs_.putUShort(KEY_SCHEMA, SCHEMA_VERSION);
    Serial.printf("[Settings] schema %u -> %u\n", stored, SCHEMA_VERSION);
  }
}

uint8_t Settings::getTheme(uint8_t def) {
  // Defaults-only mode (NVS unavailable) -> compiled default (DEFAULT_THEME).
  if (!ready_) return def;

  // getUChar returns `def` when the key is absent/unreadable, so a first boot
  // transparently yields DEFAULT_THEME without a special-case here.
  const uint8_t v = prefs_.getUChar(KEY_THEME, def);

  // Guard against a corrupted/out-of-range stored byte: only the two known
  // theme ids are valid; anything else falls back to the supplied default.
  if (v != THEME_MODERN && v != THEME_AMBER) return def;
  return v;
}

void Settings::setTheme(uint8_t theme) {
  if (!ready_) return;  // can't persist without NVS; silently no-op

  // Don't write garbage into NVS; ignore out-of-range ids.
  if (theme != THEME_MODERN && theme != THEME_AMBER) return;

  // Skip the flash write when the value is unchanged — avoids needless NVS
  // wear on a 24/7 device if a caller re-saves the same theme.
  if (prefs_.getUChar(KEY_THEME, 0xFF) == theme) return;

  prefs_.putUChar(KEY_THEME, theme);
}

uint16_t Settings::schemaVersion() {
  if (!ready_) return 0;  // defaults-only mode reports "no schema stored"
  return prefs_.getUShort(KEY_SCHEMA, 0);
}

#endif  // !KVB_NATIVE_TEST
