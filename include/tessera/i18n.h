#pragma once
// ts::i18n: translations.
// A language file maps ids to text, one per line ("aim.general.fov = Sichtfeld", '#' comments). Keys:
//   tab "aim", subtab "aim.general", group title "aim.general.targeting.title", setting "aim.general.fov",
//   its tooltip "aim.general.fov.tooltip", options "aim.general.bone.options = Kopf | Hals | Brust",
//   buttons and text "<group key>.<slug of the English text>", built-in UI "ui.*".
// export_template() writes every key with its English text, ready to translate.
#include "core.h"

namespace ts {
namespace i18n {
// Text that follows the language: a translation key, the English fallback, and arguments for
// {0}, {1}... placeholders. Resolved every time it's shown, so switching language updates it.
//   ts::i18n::text("plan.expires", "Expires {0}", {ts::i18n::date(expiry)})   ->  plan.expires = Expira em {0}
struct Text {
    std::string key, fallback;          // translation key, English text
    std::vector<std::string> args;      // {0}, {1}... in order
    std::string str() const;            // the text in the current language
};
Text text(std::string_view key, std::string_view fallback, std::vector<std::string> args = {});
// Counted text: the form for n in the current language, with {0} (or a printf %d / %lld) replaced by
// n. A language file gives a form per plural category as "<key>.zero", ".one", ".two", ".few",
// ".many" and ".other" (or the plain key for every count); which category n falls in follows the
// file's "_plural" rule: "one_other" (English, German, Spanish...; the default), "fr" (French,
// Brazilian Portuguese: 0 and 1 are "one"), "slavic" (Russian, Ukrainian, Serbian, Croatian),
// "pl" (Polish), "cs" (Czech, Slovak), "ar" (Arabic, all six) or "none" (Chinese, Japanese, Korean...).
// Without a translation: one when n is 1, else other.
//   ts::i18n::plural("files.count", n, "{0} file", "{0} files")
std::string plural(const char* key, int64_t n, const char* one, const char* other);
// How long ago a moment was ("just now", "5m ago" / "5 minutes ago", "3 weeks ago"), in the current
// language with its plural forms. long_form: whole words (keys "ui.ago_*_long"), else short.
std::string ago(int64_t unix_seconds, bool long_form = false);

// How much of a language file translates the text in use: every key Tessera and the app have shown
// (what export_template() writes), checked against the file.
struct Coverage {
    int keys = 0;                        // keys in use
    int translated = 0;                  // of them, in the file
    std::vector<std::string> missing;    // keys in use the file lacks
    std::vector<std::string> unknown;    // keys in the file nothing uses (renamed or removed ids)
    float ratio() const { return keys ? (float)translated / (float)keys : 1.f; }   // 0..1
};
// false: the file can't be read (error says why). Settings > Interface > Language shows the ratio
// beside each language that isn't complete.
bool check(const char* path, Coverage* out, std::string* error = nullptr);

// The current language reads right to left (its file says "_direction = rtl"): Arabic, Hebrew,
// Persian, Urdu. Text in those scripts is shaped and ordered for display either way.
bool rtl();
// A date in the current language's format (key "ui.date_format", strftime style, default %d/%m/%Y).
std::string date(int64_t unix_seconds);

// Load a language file, or its text. On failure nothing changes and error says why.
bool load(const char* path, std::string* error = nullptr);
bool load_text(std::string_view text, std::string* error = nullptr);
void reset();                           // back to the strings in your code
bool export_template(const char* path); // every key with its English text
// Your own strings: the translation of key, or fallback. Keys used here are listed by
// export_template() under "App strings".
const char* tr(const char* key, const char* fallback);
// Tessera's own interface text by key ("ui.none", "ui.list_empty"), in the current language. For
// components that show the same words as the built-ins.
const char* builtin(const char* key);
} // namespace i18n
} // namespace ts
