#pragma once

#include <stdbool.h>
#include <stddef.h>

#define HIGH_SCORE_COUNT 15
#define HIGH_SCORE_LOCAL_COUNT HIGH_SCORE_COUNT
#define HIGH_SCORE_REMOTE_COUNT 15
#define HIGH_SCORE_STORAGE_COUNT (HIGH_SCORE_LOCAL_COUNT + HIGH_SCORE_REMOTE_COUNT)
#define HIGH_SCORE_ORIGIN_LOCAL 'L'
#define HIGH_SCORE_ORIGIN_REMOTE 'R'
#define HIGH_SCORE_MIN_LOCAL_DISPLAY 5
#define HIGH_SCORE_INSTALL_ID_MAX 128

typedef struct HighScore {
    char initials[4];
    int score;
    char difficulty;
    char origin; // 'L' for local, 'R' for remote
} HighScore;

void highscores_set_defaults(HighScore *scores, const char *default_initials);
bool highscores_save(const HighScore *scores, const char *install_id);
bool highscores_load(HighScore *scores, char *out_install_id, size_t install_id_len);
bool highscores_save_all(const HighScore *local_scores,
                         const HighScore *remote_scores,
                         int remote_count,
                         const char *install_id);
bool highscores_load_all(HighScore *local_scores,
                         HighScore *remote_scores,
                         int *out_remote_count,
                         char *out_install_id,
                         size_t install_id_len);
void highscores_insert(HighScore *scores, int score, char difficulty, const char *initials);
void highscores_build_display(const HighScore *local_scores,
                              const HighScore *remote_scores,
                              int remote_count,
                              HighScore *out_display);
bool highscores_equal(const HighScore *a, const HighScore *b);
bool highscores_contains(const HighScore *scores, int count, const HighScore *entry);
bool highscores_install_id_valid(const char *id);
bool highscores_generate_install_id(char *out, size_t out_size);
