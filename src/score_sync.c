#include "score_sync.h"
#include "highscores.h"
#include <SDL.h>
#include <curl/curl.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Buffer {
    char *data;
    size_t size;
    size_t capacity;
} Buffer;

static const char *SCORE_SERVICE_URL = "http://localhost:3000/scores";
static const long HTTP_TIMEOUT_MS = 2000L;
static const long HTTP_CONNECT_TIMEOUT_MS = 1500L;
static const char *HTTP_USER_AGENT = "break-out/1.0";

static void buffer_init(Buffer *buf, size_t initial_capacity) {
    if (!buf) return;
    buf->data = (char *)malloc(initial_capacity);
    if (buf->data) {
        buf->data[0] = '\0';
        buf->capacity = initial_capacity;
    } else {
        buf->capacity = 0;
    }
    buf->size = 0;
}

static void buffer_free(Buffer *buf) {
    if (!buf) return;
    free(buf->data);
    buf->data = NULL;
    buf->size = 0;
    buf->capacity = 0;
}

static bool buffer_reserve(Buffer *buf, size_t needed) {
    if (!buf) return false;
    if (needed <= buf->capacity) return true;
    size_t new_cap = buf->capacity ? buf->capacity : 256;
    while (new_cap < needed) {
        new_cap *= 2;
    }
    char *new_data = (char *)realloc(buf->data, new_cap);
    if (!new_data) return false;
    buf->data = new_data;
    buf->capacity = new_cap;
    return true;
}

static bool buffer_appendf(Buffer *buf, const char *fmt, ...) {
    if (!buf || !fmt) return false;
    va_list args;
    va_start(args, fmt);
    int required = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    if (required <= 0) return false;

    size_t needed = buf->size + (size_t)required + 1;
    if (!buffer_reserve(buf, needed)) return false;

    va_start(args, fmt);
    int written = vsnprintf(buf->data + buf->size, buf->capacity - buf->size, fmt, args);
    va_end(args);
    if (written <= 0) return false;

    buf->size += (size_t)written;
    return true;
}

static size_t write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    Buffer *buf = (Buffer *)userp;
    size_t bytes = size * nmemb;
    if (!buffer_reserve(buf, buf->size + bytes + 1)) return 0;

    memcpy(buf->data + buf->size, contents, bytes);
    buf->size += bytes;
    buf->data[buf->size] = '\0';
    return bytes;
}

static int parse_remote_scores_json(const char *json, HighScore *out_scores, int max_scores) {
    if (!json || !out_scores || max_scores <= 0) return 0;

    int count = 0;
    const char *cursor = json;
    while (count < max_scores) {
        const char *init_key = strstr(cursor, "\"initial\"");
        if (!init_key) break;
        const char *diff_key = strstr(init_key, "\"difficulty\"");
        const char *score_key = strstr(init_key, "\"score\"");
        if (!diff_key || !score_key) break;

        const char *init_val_start = strchr(init_key + strlen("\"initial\""), '"');
        if (!init_val_start) break;
        init_val_start++;
        const char *init_val_end = strchr(init_val_start, '"');
        if (!init_val_end) break;
        size_t init_len = (size_t)(init_val_end - init_val_start);

        const char *diff_val_start = strchr(diff_key + strlen("\"difficulty\""), '"');
        if (!diff_val_start) break;
        diff_val_start++;
        const char *diff_val_end = strchr(diff_val_start, '"');
        if (!diff_val_end) break;

        const char *score_val_start = strchr(score_key, ':');
        if (!score_val_start) break;
        score_val_start++;
        while (*score_val_start && isspace((unsigned char)*score_val_start)) score_val_start++;

        HighScore hs = {0};
        hs.origin = HIGH_SCORE_ORIGIN_REMOTE;
        hs.difficulty = '-';
        hs.initials[0] = hs.initials[1] = hs.initials[2] = '-';
        hs.initials[3] = '\0';

        for (size_t i = 0; i < 3 && i < init_len; ++i) {
            hs.initials[i] = init_val_start[i];
        }

        if (diff_val_end > diff_val_start) {
            char d = diff_val_start[0];
            if (d >= 'a' && d <= 'z') d = (char)(d - 'a' + 'A');
            hs.difficulty = d;
        }

        hs.score = (int)strtol(score_val_start, NULL, 10);

        out_scores[count++] = hs;

        const char *advance = strchr(score_val_start, '}');
        cursor = advance ? advance : score_val_start + 1;
    }

    return count;
}

static CURL *curl_setup_common(const char *url) {
    CURL *curl = curl_easy_init();
    if (!curl) return NULL;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, HTTP_TIMEOUT_MS);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, HTTP_CONNECT_TIMEOUT_MS);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, HTTP_USER_AGENT);
    return curl;
}

static bool fetch_remote_scores(RenderState *state) {
    if (!state) return false;

    CURL *curl = curl_setup_common(SCORE_SERVICE_URL);
    if (!curl) return false;

    Buffer buf = {0};
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
        SDL_Log("score_sync: GET /scores HTTP %ld", http_code);
    } else {
        SDL_Log("score_sync: GET failed: %s", curl_easy_strerror(res));
    }

    bool ok = (res == CURLE_OK && http_code >= 200 && http_code < 300);
    if (ok && buf.data && buf.size > 0) {
        HighScore parsed[HIGH_SCORE_REMOTE_COUNT];
        for (int i = 0; i < HIGH_SCORE_REMOTE_COUNT; ++i) {
            parsed[i].score = 0;
            parsed[i].difficulty = '-';
            parsed[i].origin = HIGH_SCORE_ORIGIN_REMOTE;
            parsed[i].initials[0] = parsed[i].initials[1] = parsed[i].initials[2] = '-';
            parsed[i].initials[3] = '\0';
        }

        int parsed_count = parse_remote_scores_json(buf.data, parsed, HIGH_SCORE_REMOTE_COUNT);
        state->remote_highscore_count = parsed_count > 0 ? parsed_count : 0;

        for (int i = 0; i < HIGH_SCORE_REMOTE_COUNT; ++i) {
            if (i < state->remote_highscore_count) {
                state->remote_highscores[i] = parsed[i];
            } else {
                state->remote_highscores[i].score = 0;
                state->remote_highscores[i].difficulty = '-';
                state->remote_highscores[i].initials[0] = state->remote_highscores[i].initials[1] = state->remote_highscores[i].initials[2] = '-';
                state->remote_highscores[i].initials[3] = '\0';
                state->remote_highscores[i].origin = HIGH_SCORE_ORIGIN_REMOTE;
            }
        }

        if (state->remote_highscore_count > 0) {
            highscores_build_display(state->local_highscores,
                                     state->remote_highscores,
                                     state->remote_highscore_count,
                                     state->highscores);
            highscores_save_all(state->local_highscores,
                                state->remote_highscores,
                                state->remote_highscore_count);
            SDL_Log("score_sync: updated remote scores (count=%d)", state->remote_highscore_count);
        } else {
            SDL_Log("score_sync: no remote scores parsed");
        }
    } else if (res == CURLE_OK) {
        SDL_Log("score_sync: GET /scores returned HTTP %ld", http_code);
    }

    buffer_free(&buf);
    curl_easy_cleanup(curl);
    return ok;
}

static bool append_local_scores_json(const RenderState *state, Buffer *buf) {
    if (!state || !buf) return false;

    if (!buffer_appendf(buf, "[")) return false;
    bool first = true;
    for (int i = 0; i < HIGH_SCORE_LOCAL_COUNT; ++i) {
        const HighScore *hs = &state->local_highscores[i];
        if (hs->score <= 0) continue;
        if (!first && !buffer_appendf(buf, ",")) return false;
        if (!buffer_appendf(buf, "{\"initial\":\"%s\",\"difficulty\":\"%c\",\"score\":%d}",
                            hs->initials,
                            hs->difficulty,
                            hs->score)) {
            return false;
        }
        first = false;
    }
    if (!buffer_appendf(buf, "]")) return false;
    return buf->size > 2; // should contain at least [] and something inside
}

static void post_local_scores(const RenderState *state) {
    if (!state) return;

    Buffer payload = {0};
    buffer_init(&payload, 256);
    if (!payload.data) return;

    if (!append_local_scores_json(state, &payload)) {
        buffer_free(&payload);
        return;
    }

    CURL *curl = curl_setup_common(SCORE_SERVICE_URL);
    if (!curl) {
        buffer_free(&payload);
        return;
    }

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.data);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)payload.size);

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
        SDL_Log("score_sync: POST /scores HTTP %ld", http_code);
    } else {
        SDL_Log("score_sync: POST failed: %s", curl_easy_strerror(res));
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    buffer_free(&payload);
}

static int score_sync_thread(void *userdata) {
    RenderState *state = (RenderState *)userdata;
    if (!state) return 0;

    bool fetched = fetch_remote_scores(state);
    if (fetched) {
        post_local_scores(state);
    }
    return 0;
}

void score_sync_start(RenderState *state) {
    if (!state) return;
    static int curl_initialized = 0;
    if (!curl_initialized) {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) == 0) {
            curl_initialized = 1;
        }
    }
    SDL_Thread *t = SDL_CreateThread(score_sync_thread, "score_sync", state);
    if (t) {
        SDL_DetachThread(t);
    }
}
