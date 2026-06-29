// =============================================================================
// Settings.h — the SOLE owner of NVS / Preferences (§6.1).
//
// CONTRACT:
//  - This is the ONLY module that touches NVS. Everyone else goes through these
//    typed getters/setters so the namespace and keys stay centralized.
//  - Fixed namespace ("kvb"); documented keys; a schemaVersion so a future
//    migration can detect/upgrade an old layout.
//  - On ANY NVS error (open failure, missing key, corruption) getters return
//    the supplied/compiled default — never garbage, never a crash.
// =============================================================================
#pragma once

#include <stdint.h>

#if !defined(KVB_NATIVE_TEST)
#include <Preferences.h>
#endif

class Settings {
public:
  Settings() = default;

  // Open the NVS namespace and validate/initialize the schema version. Safe to
  // call once in setup(). On failure the object operates in defaults-only mode.
  void begin();

  // ---- Theme (THEME_MODERN / THEME_AMBER) -------------------------------
  // Persisted theme id. Returns `def` if unset/unreadable.
  uint8_t getTheme(uint8_t def);
  void    setTheme(uint8_t theme);

  // Schema version currently stored (for migrations). 0 if absent/unreadable.
  uint16_t schemaVersion();

  // ---- Documented NVS layout -------------------------------------------
  // namespace            : "kvb"
  // key "schema" (u16)   : Settings::SCHEMA_VERSION
  // key "theme"  (u8)    : THEME_MODERN | THEME_AMBER
  static constexpr const char* NAMESPACE      = "kvb";
  static constexpr const char* KEY_SCHEMA     = "schema";
  static constexpr const char* KEY_THEME      = "theme";
  static constexpr uint16_t    SCHEMA_VERSION = 1;

private:
  bool ready_ = false;  // true once NVS opened OK; false => defaults-only mode
#if !defined(KVB_NATIVE_TEST)
  Preferences prefs_;   // the single NVS handle for the "kvb" namespace
#endif
};
