#include "highscores.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct HighScoreDisk {
    char initials[4];
    int32_t score;
    char difficulty;
    uint8_t reserved[3]; // keep alignment stable and future-proof
} HighScoreDisk;

typedef struct HighScoreFileHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
} HighScoreFileHeader;

static const uint32_t HIGH_SCORE_MAGIC = 0x48534352; // "HSCR"
static const uint32_t HIGH_SCORE_VERSION = 1;
static const char *HIGH_SCORE_PATH = "highscores.dat";

static uint32_t fnv1a32_extend(uint32_t hash, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

static uint32_t checksum_high_scores(const HighScoreFileHeader *header, const HighScoreDisk *entries) {
    uint32_t hash = 2166136261u;
    hash = fnv1a32_extend(hash, (const uint8_t *)header, sizeof(*header));
    hash = fnv1a32_extend(hash, (const uint8_t *)entries, sizeof(HighScoreDisk) * HIGH_SCORE_COUNT);
    return hash;
}

static void convert_to_disk(const HighScore *scores, HighScoreDisk *out_entries) {
    memset(out_entries, 0, sizeof(HighScoreDisk) * HIGH_SCORE_COUNT);
    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        const HighScore *src = &scores[i];
        HighScoreDisk *dst = &out_entries[i];
        memcpy(dst->initials, src->initials, sizeof(dst->initials));
        dst->score = (int32_t)src->score;
        dst->difficulty = src->difficulty;
    }
}

static void convert_from_disk(const HighScoreDisk *entries, HighScore *scores, uint32_t count) {
    uint32_t limit = (count > HIGH_SCORE_COUNT) ? HIGH_SCORE_COUNT : count;
    for (uint32_t i = 0; i < limit; ++i) {
        const HighScoreDisk *src = &entries[i];
        HighScore *dst = &scores[i];
        memcpy(dst->initials, src->initials, sizeof(dst->initials));
        dst->initials[sizeof(dst->initials) - 1] = '\0';
        dst->score = src->score;
        dst->difficulty = src->difficulty;
    }
}

void highscores_set_defaults(HighScore *scores, const char *default_initials) {
    char a = default_initials && default_initials[0] ? default_initials[0] : '-';
    char b = default_initials && default_initials[1] ? default_initials[1] : '-';
    char c = default_initials && default_initials[2] ? default_initials[2] : '-';
    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        scores[i].score = 0;
        scores[i].difficulty = '-';
        scores[i].initials[0] = a;
        scores[i].initials[1] = b;
        scores[i].initials[2] = c;
        scores[i].initials[3] = '\0';
    }
}

bool highscores_save(const HighScore *scores) {
    HighScoreFileHeader header = {
        .magic = HIGH_SCORE_MAGIC,
        .version = HIGH_SCORE_VERSION,
        .count = HIGH_SCORE_COUNT,
    };

    HighScoreDisk entries[HIGH_SCORE_COUNT];
    convert_to_disk(scores, entries);
    uint32_t checksum = checksum_high_scores(&header, entries);

    FILE *f = fopen(HIGH_SCORE_PATH, "wb");
    if (!f) return false;

    bool ok = true;
    if (fwrite(&header, sizeof(header), 1, f) != 1) ok = false;
    if (ok && fwrite(entries, sizeof(entries[0]), HIGH_SCORE_COUNT, f) != HIGH_SCORE_COUNT) ok = false;
    if (ok && fwrite(&checksum, sizeof(checksum), 1, f) != 1) ok = false;
    if (fflush(f) != 0) ok = false;
    fclose(f);
    if (!ok) {
        remove(HIGH_SCORE_PATH);
    }
    return ok;
}

bool highscores_load(HighScore *scores) {
    FILE *f = fopen(HIGH_SCORE_PATH, "rb");
    if (!f) return false;

    HighScoreFileHeader header = {0};
    HighScoreDisk entries[HIGH_SCORE_COUNT];
    uint32_t file_checksum = 0;

    bool ok = true;
    if (fread(&header, sizeof(header), 1, f) != 1) ok = false;
    if (ok && header.magic != HIGH_SCORE_MAGIC) ok = false;
    if (ok && header.version != HIGH_SCORE_VERSION) ok = false;
    if (ok && header.count == 0) ok = false;
    if (ok && header.count > HIGH_SCORE_COUNT) ok = false;
    if (ok && fread(entries, sizeof(entries[0]), HIGH_SCORE_COUNT, f) != HIGH_SCORE_COUNT) ok = false;
    if (ok && fread(&file_checksum, sizeof(file_checksum), 1, f) != 1) ok = false;

    fclose(f);
    if (!ok) return false;

    uint32_t calc_checksum = checksum_high_scores(&header, entries);
    if (calc_checksum != file_checksum) return false;

    convert_from_disk(entries, scores, header.count);
    return true;
}

void highscores_insert(HighScore *scores, int score, char difficulty, const char *initials) {
    HighScore entry = {0};
    strncpy(entry.initials, initials, sizeof(entry.initials) - 1);
    entry.initials[sizeof(entry.initials) - 1] = '\0';
    entry.score = score;
    entry.difficulty = difficulty;

    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        if (score > scores[i].score) {
            for (int j = HIGH_SCORE_COUNT - 1; j > i; --j) {
                scores[j] = scores[j - 1];
            }
            scores[i] = entry;
            break;
        }
    }
}
