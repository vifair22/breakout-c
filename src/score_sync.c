#include "score_sync.h"
#include <SDL.h>
#include <curl/curl.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Buffer {
    char *data;
    size_t size;
    size_t capacity;
} Buffer;

static const char *API_BASE = "https://breakout.airies.net";
static const char *SCORES_PATH = "/scores";
static const char *TOKEN_DOMAIN = "scoreboard:v1:";
static const char *PSK = "yeeyeeyeeyee";
static const long HTTP_TIMEOUT_MS = 2000L;
static const long HTTP_CONNECT_TIMEOUT_MS = 1500L;
static const char *HTTP_USER_AGENT = "break-out/1.0";

// --- Small helpers ---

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

// --- base64url (no padding) ---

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

// --- SHA256 / HMAC-SHA256 (compact implementation) ---

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} Sha256Ctx;

static const uint32_t kSha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static uint32_t rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(Sha256Ctx *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0; i < 16; ++i) {
        m[i] = ((uint32_t)data[i * 4] << 24) | ((uint32_t)data[i * 4 + 1] << 16) |
               ((uint32_t)data[i * 4 + 2] << 8) | ((uint32_t)data[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(m[i - 15], 7) ^ rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = rotr(m[i - 2], 17) ^ rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    uint32_t a = ctx->state[0];
    uint32_t b = ctx->state[1];
    uint32_t c = ctx->state[2];
    uint32_t d = ctx->state[3];
    uint32_t e = ctx->state[4];
    uint32_t f = ctx->state[5];
    uint32_t g = ctx->state[6];
    uint32_t h = ctx->state[7];

    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + kSha256K[i] + m[i];
        uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

static void sha256_init(Sha256Ctx *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667;
    ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372;
    ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f;
    ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab;
    ctx->state[7] = 0x5be0cd19;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen] = data[i];
        ctx->datalen++;
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(Sha256Ctx *ctx, uint8_t hash[32]) {
    uint32_t i = ctx->datalen;

    ctx->data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0x00;

    ctx->bitlen += ctx->datalen * 8;
    ctx->data[63] = (uint8_t)(ctx->bitlen);
    ctx->data[62] = (uint8_t)(ctx->bitlen >> 8);
    ctx->data[61] = (uint8_t)(ctx->bitlen >> 16);
    ctx->data[60] = (uint8_t)(ctx->bitlen >> 24);
    ctx->data[59] = (uint8_t)(ctx->bitlen >> 32);
    ctx->data[58] = (uint8_t)(ctx->bitlen >> 40);
    ctx->data[57] = (uint8_t)(ctx->bitlen >> 48);
    ctx->data[56] = (uint8_t)(ctx->bitlen >> 56);
    sha256_transform(ctx, ctx->data);

    for (i = 0; i < 4; ++i) {
        hash[i]      = (ctx->state[0] >> (24 - i * 8)) & 0xFF;
        hash[i + 4]  = (ctx->state[1] >> (24 - i * 8)) & 0xFF;
        hash[i + 8]  = (ctx->state[2] >> (24 - i * 8)) & 0xFF;
        hash[i + 12] = (ctx->state[3] >> (24 - i * 8)) & 0xFF;
        hash[i + 16] = (ctx->state[4] >> (24 - i * 8)) & 0xFF;
        hash[i + 20] = (ctx->state[5] >> (24 - i * 8)) & 0xFF;
        hash[i + 24] = (ctx->state[6] >> (24 - i * 8)) & 0xFF;
        hash[i + 28] = (ctx->state[7] >> (24 - i * 8)) & 0xFF;
    }
}

static void hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *msg, size_t msg_len, uint8_t out[32]) {
    uint8_t ipad[64];
    uint8_t opad[64];
    uint8_t key_block[64];
    memset(key_block, 0, sizeof(key_block));

    if (key_len > sizeof(key_block)) {
        Sha256Ctx tmp;
        sha256_init(&tmp);
        sha256_update(&tmp, key, key_len);
        sha256_final(&tmp, key_block);
    } else {
        memcpy(key_block, key, key_len);
    }

    for (size_t i = 0; i < sizeof(key_block); ++i) {
        ipad[i] = key_block[i] ^ 0x36;
        opad[i] = key_block[i] ^ 0x5c;
    }

    uint8_t inner_hash[32];
    Sha256Ctx inner;
    sha256_init(&inner);
    sha256_update(&inner, ipad, sizeof(ipad));
    sha256_update(&inner, msg, msg_len);
    sha256_final(&inner, inner_hash);

    Sha256Ctx outer;
    sha256_init(&outer);
    sha256_update(&outer, opad, sizeof(opad));
    sha256_update(&outer, inner_hash, sizeof(inner_hash));
    sha256_final(&outer, out);
}

// --- Domain-specific helpers ---

static char map_difficulty(char d) {
    if (d == 'E' || d == 'e') return 'E';
    if (d == 'H' || d == 'h') return 'H';
    return 'M';
}

static int clamp_score(int score) {
    if (score < 0) return 0;
    if (score > 99998) return 99998;
    return score;
}

static void normalize_initials(const char *raw, char out[4]) {
    char tmp[4] = {'_', '_', '_', '\0'};
    int idx = 0;
    if (raw) {
        for (const char *p = raw; *p && idx < 3; ++p) {
            char c = (char)toupper((unsigned char)*p);
            if (isalnum((unsigned char)c)) {
                tmp[idx++] = c;
            }
        }
    }
    while (idx < 3) {
        tmp[idx++] = '_';
    }
    memcpy(out, tmp, 4);
}

static bool derive_api_token(const char *install_id, char *out_token, size_t out_len) {
    if (!install_id || !out_token || out_len == 0) return false;
    size_t msg_len = strlen(TOKEN_DOMAIN) + strlen(install_id);
    char *msg = (char *)malloc(msg_len + 1);
    if (!msg) return false;
    strcpy(msg, TOKEN_DOMAIN);
    strcat(msg, install_id);

    uint8_t mac[32];
    hmac_sha256((const uint8_t *)PSK, strlen(PSK), (const uint8_t *)msg, strlen(msg), mac);
    free(msg);

    size_t written = base64url_encode(mac, sizeof(mac), out_token, out_len);
    return written > 0 && written < out_len;
}

// --- HTTP helpers ---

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

static int parse_remote_scores_json(const char *json, HighScore *out_scores, int max_scores) {
    if (!json || !out_scores || max_scores <= 0) return 0;

    int count = 0;
    const char *cursor = json;
    while (count < max_scores) {
        const char *init_key = strstr(cursor, "\"initial\"");
        const char *diff_key = strstr(cursor, "\"difficulty\"");
        const char *score_key = strstr(cursor, "\"score\"");
        if (!init_key || !diff_key || !score_key) break;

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
        hs.difficulty = 'M';
        hs.initials[0] = hs.initials[1] = hs.initials[2] = '_';
        hs.initials[3] = '\0';

        for (size_t i = 0; i < 3 && i < init_len; ++i) {
            hs.initials[i] = init_val_start[i];
        }

        if (diff_val_end > diff_val_start) {
            hs.difficulty = map_difficulty(diff_val_start[0]);
        }

        hs.score = clamp_score((int)strtol(score_val_start, NULL, 10));

        out_scores[count++] = hs;

        const char *advance = strchr(score_val_start, '}');
        cursor = advance ? advance : score_val_start + 1;
    }

    return count;
}

static bool fetch_remote_scores(ScoreService *service, const char *install_id, const char *token) {
    if (!service || !install_id || !token) return false;

    char url[256];
    snprintf(url, sizeof(url), "%s%s", API_BASE, SCORES_PATH);

    CURL *curl = curl_setup_common(url);
    if (!curl) return false;

    Buffer buf = {0};
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);

    struct curl_slist *headers = NULL;
    char install_hdr[160];
    char token_hdr[256];
    snprintf(install_hdr, sizeof(install_hdr), "x-install-id: %s", install_id);
    snprintf(token_hdr, sizeof(token_hdr), "x-api-key: %s", token);
    headers = curl_slist_append(headers, install_hdr);
    headers = curl_slist_append(headers, token_hdr);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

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
            parsed[i].difficulty = 'M';
            parsed[i].origin = HIGH_SCORE_ORIGIN_REMOTE;
            parsed[i].initials[0] = parsed[i].initials[1] = parsed[i].initials[2] = '_';
            parsed[i].initials[3] = '\0';
        }

        int parsed_count = parse_remote_scores_json(buf.data, parsed, HIGH_SCORE_REMOTE_COUNT);
        score_service_submit_remote(service, parsed, parsed_count, true);
        SDL_Log("score_sync: applied %d remote scores", parsed_count);
    } else if (res == CURLE_OK) {
        SDL_Log("score_sync: GET /scores returned HTTP %ld", http_code);
    }

    curl_slist_free_all(headers);
    buffer_free(&buf);
    curl_easy_cleanup(curl);
    return ok;
}

static bool post_single_score(const HighScore *hs, const char *install_id, const char *token, CURL *curl_shared) {
    if (!hs || !install_id || !token || !curl_shared) return false;

    char url[256];
    snprintf(url, sizeof(url), "%s%s", API_BASE, SCORES_PATH);

    Buffer payload = {0};
    buffer_init(&payload, 128);

    char norm_initials[4];
    normalize_initials(hs->initials, norm_initials);
    char diff = map_difficulty(hs->difficulty);
    int score = clamp_score(hs->score);

    if (!buffer_appendf(&payload, "{\"initial\":\"%s\",\"difficulty\":\"%c\",\"score\":%d}",
                        norm_initials,
                        diff,
                        score)) {
        buffer_free(&payload);
        return false;
    }

    struct curl_slist *headers = NULL;
    char install_hdr[160];
    char token_hdr[256];
    snprintf(install_hdr, sizeof(install_hdr), "x-install-id: %s", install_id);
    snprintf(token_hdr, sizeof(token_hdr), "x-api-key: %s", token);
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, install_hdr);
    headers = curl_slist_append(headers, token_hdr);

    curl_easy_reset(curl_shared);
    curl_easy_setopt(curl_shared, CURLOPT_URL, url);
    curl_easy_setopt(curl_shared, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl_shared, CURLOPT_TIMEOUT_MS, HTTP_TIMEOUT_MS);
    curl_easy_setopt(curl_shared, CURLOPT_CONNECTTIMEOUT_MS, HTTP_CONNECT_TIMEOUT_MS);
    curl_easy_setopt(curl_shared, CURLOPT_USERAGENT, HTTP_USER_AGENT);
    Buffer resp = {0};
    curl_easy_setopt(curl_shared, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl_shared, CURLOPT_POST, 1L);
    curl_easy_setopt(curl_shared, CURLOPT_POSTFIELDS, payload.data);
    curl_easy_setopt(curl_shared, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)payload.size);
    curl_easy_setopt(curl_shared, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl_shared, CURLOPT_WRITEDATA, &resp);

    CURLcode res = curl_easy_perform(curl_shared);
    long http_code = 0;
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl_shared, CURLINFO_RESPONSE_CODE, &http_code);
    }

    curl_slist_free_all(headers);
    buffer_free(&payload);
    SDL_Log("score_sync: POST /scores HTTP %ld (score=%d, diff=%c, init=%s)", http_code, score, diff, norm_initials);
    buffer_free(&resp);

    return res == CURLE_OK && http_code >= 200 && http_code < 300;
}

static void post_local_scores(ScoreService *service, const char *install_id, const char *token) {
    if (!service || !install_id || !token) return;

    HighScore locals[HIGH_SCORE_LOCAL_COUNT];
    int local_count = 0;
    if (!score_service_copy_local(service, locals, &local_count)) return;

    CURL *curl = curl_easy_init();
    if (!curl) return;

    int limit = local_count;
    if (limit < 0) limit = 0;
    if (limit > HIGH_SCORE_LOCAL_COUNT) limit = HIGH_SCORE_LOCAL_COUNT;

    int sent = 0;
    for (int i = 0; i < limit; ++i) {
        const HighScore *hs = &locals[i];
        if (hs->score <= 0) continue;
        if (post_single_score(hs, install_id, token, curl)) {
            sent++;
        }
    }

    SDL_Log("score_sync: posted %d local scores", sent);
    curl_easy_cleanup(curl);
}

// --- threading glue ---

static SDL_SpinLock curl_init_lock = 0;
static SDL_atomic_t curl_initialized;

static bool ensure_curl_global(void) {
    if (SDL_AtomicGet(&curl_initialized)) return true;
    SDL_AtomicLock(&curl_init_lock);
    if (!SDL_AtomicGet(&curl_initialized)) {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) == 0) {
            SDL_AtomicSet(&curl_initialized, 1);
        }
    }
    SDL_AtomicUnlock(&curl_init_lock);
    return SDL_AtomicGet(&curl_initialized) != 0;
}

static int score_sync_thread(void *userdata) {
    ScoreService *service = (ScoreService *)userdata;
    if (!service) return 0;

    char install_id[HIGH_SCORE_INSTALL_ID_MAX + 1] = {0};
    if (!score_service_get_install_id(service, install_id, sizeof(install_id)) ||
        !highscores_install_id_valid(install_id)) {
        SDL_Log("score_sync: missing or invalid install id");
        score_service_sync_release(service);
        return 0;
    }

    char token[128] = {0};
    if (!derive_api_token(install_id, token, sizeof(token))) {
        SDL_Log("score_sync: failed to derive API token");
        score_service_sync_release(service);
        return 0;
    }

    SDL_Log("score_sync: begin sync");
    fetch_remote_scores(service, install_id, token);
    post_local_scores(service, install_id, token);
    SDL_Log("score_sync: end sync");

    score_service_sync_release(service);
    return 0;
}

void score_sync_start(ScoreService *service) {
    if (!service) return;
    if (!score_service_sync_acquire(service)) {
        return;
    }

    if (!ensure_curl_global()) {
        score_service_sync_release(service);
        return;
    }

    SDL_Thread *t = SDL_CreateThread(score_sync_thread, "score_sync", service);
    if (t) {
        SDL_DetachThread(t);
    } else {
        score_service_sync_release(service);
    }
}
