#include "banned_words.h"
#include <ctype.h>
#include <stddef.h>
#include <string.h>

static const char kBannedWords[][4] = {
    "ass", "fuc", "fuk", "fuq", "fux", "fck", "coc", "cok", "coq", "kox", "koc", "kok", "koq",
    "cac", "cak", "caq", "kac", "kak", "kaq", "dic", "dik", "diq", "dix", "dck", "pns", "psy",
    "fag", "fgt", "ngr", "nig", "cnt", "knt", "sht", "dsh", "twt", "bch", "cum", "clt", "kum",
    "klt", "suc", "suk", "suq", "sck", "lic", "lik", "liq", "lck", "jiz", "jzz", "gay", "gey",
    "gei", "gai", "vag", "vgn", "sjv", "fap", "prn", "lol", "jew", "joo", "gvr", "pus", "pis",
    "pss", "snm", "tit", "fku", "fcu", "fqu", "hor", "slt", "jap", "wop", "kik", "kyk", "kyc",
    "kyq", "dyk", "dyq", "dyc", "kkk", "jyz", "prk", "prc", "prq", "mic", "mik", "miq", "myc",
    "myk", "myq", "guc", "guk", "guq", "giz", "gzz", "sex", "sxx", "sxi", "sxe", "sxy", "xxx",
    "wac", "wak", "waq", "wck", "pot", "thc", "vaj", "vjn", "nut", "std", "lsd", "poo", "azn",
    "pcp", "dmn", "orl", "anl", "ans", "muf", "mff", "phk", "phc", "phq", "xtc", "tok", "toc",
    "toq", "mlf", "rac", "rak", "raq", "rck", "sac", "sak", "saq", "pms", "nad", "ndz", "nds",
    "wtf", "sol", "sob", "fob", "sfu"
};
static const size_t kBannedWordsCount = sizeof(kBannedWords) / sizeof(kBannedWords[0]);

static bool normalize_initials(const char *src, char out[4]) {
    if (!src || !out) return false;
    for (int i = 0; i < 3; ++i) {
        char c = src[i];
        if (c == '\0') return false;
        if (!isalnum((unsigned char)c)) return false;
        out[i] = (char)tolower((unsigned char)c);
    }
    out[3] = '\0';
    return true;
}

bool banned_words_is_banned(const char initials[4]) {
    char normalized[4];
    if (!normalize_initials(initials, normalized)) return false;
    for (size_t i = 0; i < kBannedWordsCount; ++i) {
        if (strncmp(normalized, kBannedWords[i], sizeof(normalized)) == 0) {
            return true;
        }
    }
    return false;
}
