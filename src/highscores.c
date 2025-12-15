#include "highscores.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "banned_words.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt")
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/random.h>
#endif

typedef struct HighScoreDisk {
    char initials[4];
    int32_t score;
    char difficulty;
    char origin;
    uint8_t reserved[2]; // keep alignment stable and future-proof
} HighScoreDisk;

typedef struct HighScoreFileHeaderV1 {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
} HighScoreFileHeaderV1;

typedef struct HighScoreFileHeaderV2 {
    uint32_t magic;
    uint32_t version;
    uint32_t local_count;
    uint32_t remote_count;
} HighScoreFileHeaderV2;

static const uint32_t HIGH_SCORE_MAGIC = 0x48534352; // "HSCR"
static const uint32_t HIGH_SCORE_VERSION = 3;
static const char *HIGH_SCORE_FILENAME = "highscores.dat";

typedef struct HighScoreFileHeaderV3 {
    uint32_t magic;
    uint32_t version;
    uint32_t local_count;
    uint32_t remote_count;
    char install_id[HIGH_SCORE_INSTALL_ID_MAX];
} HighScoreFileHeaderV3;

static const char kInitialsPlaceholder[4] = {'?', '?', '?', '\0'};

static const char *high_score_path(void) {
    static char path[1024];
    static bool initialized = false;
    if (initialized) return path;

    // Default to the working directory if SDL can't give us a per-user path.
    const char *fallback = HIGH_SCORE_FILENAME;
    strncpy(path, fallback, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';

    char *pref_path = SDL_GetPrefPath("XxI0NICxX", "break-out");
    if (pref_path) {
        size_t base_len = strlen(pref_path);
        size_t file_len = strlen(HIGH_SCORE_FILENAME);
        if (base_len + file_len + 1 < sizeof(path)) {
            memcpy(path, pref_path, base_len);
            memcpy(path + base_len, HIGH_SCORE_FILENAME, file_len + 1);
        }
        SDL_free(pref_path);
    }

    initialized = true;
    return path;
}

static void sanitize_initials_if_banned(char initials[4]) {
    if (!initials) return;
    if (banned_words_is_banned(initials)) {
        memcpy(initials, kInitialsPlaceholder, sizeof(kInitialsPlaceholder));
    }
}

static bool fill_random_bytes(uint8_t *out, size_t len) {
    if (!out || len == 0) return false;
#if defined(_WIN32)
    NTSTATUS status = BCryptGenRandom(NULL, out, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    return status == 0;
#elif defined(__APPLE__)
    arc4random_buf(out, len);
    return true;
#else
    ssize_t got = getrandom(out, len, 0);
    if (got == (ssize_t)len) return true;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return false;
    size_t total = 0;
    while (total < len) {
        ssize_t n = read(fd, out + total, len - total);
        if (n <= 0) break;
        total += (size_t)n;
    }
    close(fd);
    return total == len;
#endif
}

static const char *kBase64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t base64url_encode(const uint8_t *data, size_t len, char *out, size_t out_size) {
    if (!data || !out || out_size == 0) return 0;
    size_t encoded_len = ((len + 2) / 3) * 4;
    if (encoded_len + 1 > out_size) return 0;

    size_t out_idx = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t octet_a = data[i];
        uint32_t octet_b = (i + 1 < len) ? data[i + 1] : 0;
        uint32_t octet_c = (i + 2 < len) ? data[i + 2] : 0;

        uint32_t triple = (octet_a << 16) | (octet_b << 8) | octet_c;

        out[out_idx++] = kBase64Alphabet[(triple >> 18) & 0x3F];
        out[out_idx++] = kBase64Alphabet[(triple >> 12) & 0x3F];
        out[out_idx++] = (i + 1 < len) ? kBase64Alphabet[(triple >> 6) & 0x3F] : '=';
        out[out_idx++] = (i + 2 < len) ? kBase64Alphabet[triple & 0x3F] : '=';
    }

    // Convert to URL-safe and strip padding.
    size_t final_len = out_idx;
    for (size_t i = 0; i < out_idx; ++i) {
        if (out[i] == '+') out[i] = '-';
        else if (out[i] == '/') out[i] = '_';
    }
    while (final_len > 0 && out[final_len - 1] == '=') {
        final_len--;
    }
    out[final_len] = '\0';
    return final_len;
}

static size_t copy_install_id(const char *src, char *dst, size_t dst_size) {
    if (!dst || dst_size == 0) return 0;
    dst[0] = '\0';
    if (!src) return 0;
    size_t len = strlen(src);
    if (len >= dst_size) len = dst_size - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
    return len;
}

bool highscores_install_id_valid(const char *id) {
    if (!id) return false;
    size_t len = strlen(id);
    if (len < 4 || len > HIGH_SCORE_INSTALL_ID_MAX) return false;
    for (size_t i = 0; i < len; ++i) {
        char c = id[i];
        if (isalnum((unsigned char)c) || c == ':' || c == '_' || c == '-') continue;
        return false;
    }
    return true;
}

bool highscores_generate_install_id(char *out, size_t out_size) {
    if (!out || out_size == 0) return false;
    uint8_t bytes[16];
    if (!fill_random_bytes(bytes, sizeof(bytes))) return false;
    size_t written = base64url_encode(bytes, sizeof(bytes), out, out_size);
    return written > 0 && written < out_size;
}
static char normalize_origin(char origin) {
    if (origin == HIGH_SCORE_ORIGIN_REMOTE || origin == 'r') return HIGH_SCORE_ORIGIN_REMOTE;
    return HIGH_SCORE_ORIGIN_LOCAL;
}

static uint32_t fnv1a32_extend(uint32_t hash, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

static uint32_t checksum_high_scores_v1(const HighScoreFileHeaderV1 *header, const HighScoreDisk *entries) {
    uint32_t hash = 2166136261u;
    hash = fnv1a32_extend(hash, (const uint8_t *)header, sizeof(*header));
    uint32_t count = header->count;
    if (count > HIGH_SCORE_LOCAL_COUNT) count = HIGH_SCORE_LOCAL_COUNT;
    hash = fnv1a32_extend(hash, (const uint8_t *)entries, sizeof(HighScoreDisk) * count);
    return hash;
}

static uint32_t checksum_high_scores_v2(const HighScoreFileHeaderV2 *header, const HighScoreDisk *entries) {
    uint32_t hash = 2166136261u;
    hash = fnv1a32_extend(hash, (const uint8_t *)header, sizeof(*header));
    uint32_t total = header->local_count + header->remote_count;
    if (total > HIGH_SCORE_STORAGE_COUNT) total = HIGH_SCORE_STORAGE_COUNT;
    hash = fnv1a32_extend(hash, (const uint8_t *)entries, sizeof(HighScoreDisk) * total);
    return hash;
}

static uint32_t checksum_high_scores_v3(const HighScoreFileHeaderV3 *header, const HighScoreDisk *entries) {
    uint32_t hash = 2166136261u;
    hash = fnv1a32_extend(hash, (const uint8_t *)header, sizeof(*header));
    uint32_t total = header->local_count + header->remote_count;
    if (total > HIGH_SCORE_STORAGE_COUNT) total = HIGH_SCORE_STORAGE_COUNT;
    hash = fnv1a32_extend(hash, (const uint8_t *)entries, sizeof(HighScoreDisk) * total);
    return hash;
}

static void convert_to_disk(const HighScore *scores, uint32_t count, HighScoreDisk *out_entries) {
    for (uint32_t i = 0; i < count; ++i) {
        const HighScore *src = &scores[i];
        HighScoreDisk *dst = &out_entries[i];
        memcpy(dst->initials, src->initials, sizeof(dst->initials));
        dst->score = (int32_t)src->score;
        dst->difficulty = src->difficulty;
        dst->origin = normalize_origin(src->origin);
        dst->reserved[0] = 0;
        dst->reserved[1] = 0;
    }
}

static void convert_from_disk(const HighScoreDisk *entries, HighScore *scores, uint32_t count, uint32_t max_out) {
    uint32_t limit = (count > max_out) ? max_out : count;
    for (uint32_t i = 0; i < limit; ++i) {
        const HighScoreDisk *src = &entries[i];
        HighScore *dst = &scores[i];
        memcpy(dst->initials, src->initials, sizeof(dst->initials));
        dst->initials[sizeof(dst->initials) - 1] = '\0';
        dst->score = src->score;
        dst->difficulty = src->difficulty;
        dst->origin = normalize_origin(src->origin);
    }
}

void highscores_set_defaults(HighScore *scores, const char *default_initials) {
    char a = default_initials && default_initials[0] ? default_initials[0] : '-';
    char b = default_initials && default_initials[1] ? default_initials[1] : '-';
    char c = default_initials && default_initials[2] ? default_initials[2] : '-';
    for (int i = 0; i < HIGH_SCORE_LOCAL_COUNT; ++i) {
        scores[i].score = 0;
        scores[i].difficulty = '-';
        scores[i].origin = HIGH_SCORE_ORIGIN_LOCAL;
        scores[i].initials[0] = a;
        scores[i].initials[1] = b;
        scores[i].initials[2] = c;
        scores[i].initials[3] = '\0';
    }
}

bool highscores_save(const HighScore *scores, const char *install_id) {
    return highscores_save_all(scores, NULL, 0, install_id);
}

bool highscores_save_all(const HighScore *local_scores,
                         const HighScore *remote_scores,
                         int remote_count,
                         const char *install_id) {
    int remote_clamped = remote_count;
    if (!remote_scores || remote_clamped < 0) remote_clamped = 0;
    if (remote_clamped > HIGH_SCORE_REMOTE_COUNT) remote_clamped = HIGH_SCORE_REMOTE_COUNT;

    HighScoreFileHeaderV3 header = {
        .magic = HIGH_SCORE_MAGIC,
        .version = HIGH_SCORE_VERSION,
        .local_count = HIGH_SCORE_LOCAL_COUNT,
        .remote_count = (uint32_t)remote_clamped,
    };
    memset(header.install_id, 0, sizeof(header.install_id));
    if (install_id) {
        copy_install_id(install_id, header.install_id, sizeof(header.install_id));
    }

    uint32_t total = header.local_count + header.remote_count;
    if (total > HIGH_SCORE_STORAGE_COUNT) total = HIGH_SCORE_STORAGE_COUNT;

    HighScore local_copy[HIGH_SCORE_LOCAL_COUNT];
    const HighScore *local_src = local_scores;
    if (local_scores) {
        memcpy(local_copy, local_scores, sizeof(local_copy));
        for (uint32_t i = 0; i < header.local_count; ++i) {
            sanitize_initials_if_banned(local_copy[i].initials);
        }
        local_src = local_copy;
    } else {
        memset(local_copy, 0, sizeof(local_copy));
        local_src = local_copy;
    }

    HighScoreDisk entries[HIGH_SCORE_STORAGE_COUNT];
    memset(entries, 0, sizeof(entries));
    convert_to_disk(local_src, header.local_count, entries);
    if (header.remote_count > 0 && remote_scores) {
        convert_to_disk(remote_scores, header.remote_count, entries + header.local_count);
    }

    uint32_t checksum = checksum_high_scores_v3(&header, entries);

    const char *path = high_score_path();
    FILE *f = fopen(path, "wb");
    if (!f) return false;

    bool ok = true;
    if (fwrite(&header, sizeof(header), 1, f) != 1) ok = false;
    if (ok && fwrite(entries, sizeof(entries[0]), total, f) != total) ok = false;
    if (ok && fwrite(&checksum, sizeof(checksum), 1, f) != 1) ok = false;
    if (fflush(f) != 0) ok = false;
    fclose(f);
    if (!ok) {
        remove(path);
    }
    return ok;
}

bool highscores_load(HighScore *scores, char *out_install_id, size_t install_id_len) {
    HighScore remote_dummy[HIGH_SCORE_REMOTE_COUNT];
    int remote_dummy_count = 0;
    return highscores_load_all(scores, remote_dummy, &remote_dummy_count, out_install_id, install_id_len);
}

bool highscores_load_all(HighScore *local_scores,
                         HighScore *remote_scores,
                         int *out_remote_count,
                         char *out_install_id,
                         size_t install_id_len) {
    if (out_remote_count) *out_remote_count = 0;
    const char *path = high_score_path();
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    uint32_t magic = 0;
    uint32_t version = 0;
    bool ok = true;

    if (fread(&magic, sizeof(magic), 1, f) != 1) ok = false;
    if (ok && fread(&version, sizeof(version), 1, f) != 1) ok = false;
    if (ok && magic != HIGH_SCORE_MAGIC) ok = false;

    if (!ok) {
        fclose(f);
        return false;
    }

    if (version == 1) {
        HighScoreFileHeaderV1 header_v1 = {0};
        header_v1.magic = magic;
        header_v1.version = version;
        if (fread(&header_v1.count, sizeof(header_v1.count), 1, f) != 1) ok = false;
        if (ok && header_v1.count == 0) ok = false;
        if (ok && header_v1.count > HIGH_SCORE_LOCAL_COUNT) ok = false;

        HighScoreDisk entries[HIGH_SCORE_LOCAL_COUNT];
        uint32_t file_checksum = 0;
        if (ok && fread(entries, sizeof(entries[0]), HIGH_SCORE_LOCAL_COUNT, f) != HIGH_SCORE_LOCAL_COUNT) ok = false;
        if (ok && fread(&file_checksum, sizeof(file_checksum), 1, f) != 1) ok = false;
        fclose(f);
        if (!ok) return false;

        uint32_t calc_checksum = checksum_high_scores_v1(&header_v1, entries);
        if (calc_checksum != file_checksum) return false;

        if (local_scores) {
            convert_from_disk(entries, local_scores, header_v1.count, HIGH_SCORE_LOCAL_COUNT);
        }
        if (remote_scores && out_remote_count) {
            *out_remote_count = 0;
        }
        if (out_install_id && install_id_len > 0) {
            out_install_id[0] = '\0';
        }
        return true;
    }

    if (version == 2) {
        HighScoreFileHeaderV2 header_v2 = {0};
        header_v2.magic = magic;
        header_v2.version = version;
        if (fread(&header_v2.local_count, sizeof(header_v2.local_count), 1, f) != 1) ok = false;
        if (ok && fread(&header_v2.remote_count, sizeof(header_v2.remote_count), 1, f) != 1) ok = false;
        if (ok && header_v2.local_count != HIGH_SCORE_LOCAL_COUNT) ok = false;
        if (ok && header_v2.remote_count > HIGH_SCORE_REMOTE_COUNT) ok = false;

        uint32_t total = header_v2.local_count + header_v2.remote_count;
        if (total > HIGH_SCORE_STORAGE_COUNT) ok = false;

        HighScoreDisk entries[HIGH_SCORE_STORAGE_COUNT];
        uint32_t file_checksum = 0;
        if (ok && fread(entries, sizeof(entries[0]), total, f) != total) ok = false;
        if (ok && fread(&file_checksum, sizeof(file_checksum), 1, f) != 1) ok = false;

        fclose(f);
        if (!ok) return false;

        uint32_t calc_checksum = checksum_high_scores_v2(&header_v2, entries);
        if (calc_checksum != file_checksum) return false;

        if (local_scores) {
            convert_from_disk(entries, local_scores, header_v2.local_count, HIGH_SCORE_LOCAL_COUNT);
        }
        if (remote_scores && out_remote_count) {
            convert_from_disk(entries + header_v2.local_count,
                              remote_scores,
                              header_v2.remote_count,
                              HIGH_SCORE_REMOTE_COUNT);
            *out_remote_count = (int)header_v2.remote_count;
        }
        if (out_install_id && install_id_len > 0) {
            out_install_id[0] = '\0';
        }
        return true;
    }

    if (version != HIGH_SCORE_VERSION) {
        fclose(f);
        return false;
    }

    HighScoreFileHeaderV3 header_v3 = {0};
    header_v3.magic = magic;
    header_v3.version = version;
    if (fread(&header_v3.local_count, sizeof(header_v3.local_count), 1, f) != 1) ok = false;
    if (ok && fread(&header_v3.remote_count, sizeof(header_v3.remote_count), 1, f) != 1) ok = false;
    if (ok && fread(&header_v3.install_id, sizeof(header_v3.install_id), 1, f) != 1) ok = false;
    if (ok && header_v3.local_count != HIGH_SCORE_LOCAL_COUNT) ok = false;
    if (ok && header_v3.remote_count > HIGH_SCORE_REMOTE_COUNT) ok = false;

    uint32_t total = header_v3.local_count + header_v3.remote_count;
    if (total > HIGH_SCORE_STORAGE_COUNT) ok = false;

    HighScoreDisk entries[HIGH_SCORE_STORAGE_COUNT];
    uint32_t file_checksum = 0;
    if (ok && fread(entries, sizeof(entries[0]), total, f) != total) ok = false;
    if (ok && fread(&file_checksum, sizeof(file_checksum), 1, f) != 1) ok = false;

    fclose(f);
    if (!ok) return false;

    uint32_t calc_checksum = checksum_high_scores_v3(&header_v3, entries);
    if (calc_checksum != file_checksum) return false;

    header_v3.install_id[sizeof(header_v3.install_id) - 1] = '\0';

    if (local_scores) {
        convert_from_disk(entries, local_scores, header_v3.local_count, HIGH_SCORE_LOCAL_COUNT);
    }
    if (remote_scores && out_remote_count) {
        convert_from_disk(entries + header_v3.local_count,
                          remote_scores,
                          header_v3.remote_count,
                          HIGH_SCORE_REMOTE_COUNT);
        *out_remote_count = (int)header_v3.remote_count;
    }
    if (out_install_id && install_id_len > 0) {
        copy_install_id(header_v3.install_id, out_install_id, install_id_len);
    }

    return true;
}

typedef struct HighScoreMergeEntry {
    HighScore hs;
    int source_index;
    bool is_local;
} HighScoreMergeEntry;

static int compare_merge_entries(const void *lhs, const void *rhs) {
    const HighScoreMergeEntry *a = (const HighScoreMergeEntry *)lhs;
    const HighScoreMergeEntry *b = (const HighScoreMergeEntry *)rhs;

    if (a->hs.score > b->hs.score) return -1;
    if (a->hs.score < b->hs.score) return 1;
    if (a->is_local != b->is_local) return a->is_local ? -1 : 1; // prefer local on ties
    return a->source_index - b->source_index;
}

bool highscores_equal(const HighScore *a, const HighScore *b) {
    if (a->score != b->score) return false;
    if (a->difficulty != b->difficulty) return false;
    return strncmp(a->initials, b->initials, sizeof(a->initials)) == 0;
}

bool highscores_contains(const HighScore *scores, int count, const HighScore *entry) {
    if (!scores || !entry) return false;
    if (count < 0) count = 0;
    for (int i = 0; i < count; ++i) {
        if (highscores_equal(&scores[i], entry)) {
            return true;
        }
    }
    return false;
}

void highscores_build_display(const HighScore *local_scores,
                              const HighScore *remote_scores,
                              int remote_count,
                              HighScore *out_display) {
    if (!local_scores || !out_display) return;

    HighScoreMergeEntry merged[HIGH_SCORE_STORAGE_COUNT] = {0};
    int merged_count = 0;
    bool selected_local[HIGH_SCORE_COUNT] = {false};

    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        merged[merged_count].hs = local_scores[i];
        merged[merged_count].hs.origin = normalize_origin(local_scores[i].origin);
        merged[merged_count].source_index = i;
        merged[merged_count].is_local = true;
        merged_count++;
    }

    int remote_limit = remote_count;
    if (remote_limit < 0) remote_limit = 0;
    if (remote_limit > HIGH_SCORE_REMOTE_COUNT) remote_limit = HIGH_SCORE_REMOTE_COUNT;
    if (!remote_scores) remote_limit = 0;
    for (int i = 0; i < remote_limit; ++i) {
        HighScore remote = remote_scores[i];
        remote.origin = HIGH_SCORE_ORIGIN_REMOTE;

        bool duplicate = false;
        for (int j = 0; j < merged_count; ++j) {
            if (highscores_equal(&remote, &merged[j].hs)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        merged[merged_count].hs = remote;
        merged[merged_count].source_index = i;
        merged[merged_count].is_local = false;
        merged_count++;
    }

    qsort(merged, (size_t)merged_count, sizeof(HighScoreMergeEntry), compare_merge_entries);

    HighScoreMergeEntry selection[HIGH_SCORE_COUNT];
    int selection_count = HIGH_SCORE_COUNT;
    for (int i = 0; i < selection_count; ++i) {
        selection[i] = merged[i];
        if (selection[i].is_local) {
            selected_local[selection[i].source_index] = true;
        }
    }

    int local_in_selection = 0;
    for (int i = 0; i < selection_count; ++i) {
        if (selection[i].is_local) local_in_selection++;
    }

    if (local_in_selection < HIGH_SCORE_MIN_LOCAL_DISPLAY) {
        HighScoreMergeEntry extra_locals[HIGH_SCORE_COUNT];
        int extra_local_count = 0;
        for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
            if (selected_local[i]) continue;
            extra_locals[extra_local_count].hs = local_scores[i];
            extra_locals[extra_local_count].hs.origin = normalize_origin(local_scores[i].origin);
            extra_locals[extra_local_count].source_index = i;
            extra_locals[extra_local_count].is_local = true;
            extra_local_count++;
        }

        int extra_idx = 0;
        for (int sel = selection_count - 1;
             sel >= 0 && local_in_selection < HIGH_SCORE_MIN_LOCAL_DISPLAY && extra_idx < extra_local_count;
             --sel) {
            if (selection[sel].is_local) continue;
            selection[sel] = extra_locals[extra_idx++];
            local_in_selection++;
        }
    }

    qsort(selection, (size_t)selection_count, sizeof(HighScoreMergeEntry), compare_merge_entries);

    for (int i = 0; i < selection_count; ++i) {
        out_display[i] = selection[i].hs;
        out_display[i].origin = normalize_origin(out_display[i].origin);
    }
}

void highscores_insert(HighScore *scores, int score, char difficulty, const char *initials) {
    HighScore entry = {0};
    strncpy(entry.initials, initials, sizeof(entry.initials) - 1);
    entry.initials[sizeof(entry.initials) - 1] = '\0';
    entry.score = score;
    entry.difficulty = difficulty;
    entry.origin = HIGH_SCORE_ORIGIN_LOCAL;

    sanitize_initials_if_banned(entry.initials);

    if (highscores_contains(scores, HIGH_SCORE_COUNT, &entry)) {
        return; // already have this exact score/initials/difficulty triplet
    }

    bool inserted = false;
    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        if (score > scores[i].score) {
            for (int j = HIGH_SCORE_COUNT - 1; j > i; --j) {
                scores[j] = scores[j - 1];
            }
            scores[i] = entry;
            inserted = true;
            break;
        }
    }
    if (!inserted) {
        // Keep the newest local score even if it doesn't beat the board.
        scores[HIGH_SCORE_COUNT - 1] = entry;
    }
}
