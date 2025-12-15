#include "score_service.h"
#include <string.h>
#include <stdlib.h>

typedef enum ScoreEventType {
    SCORE_EVT_INSERT_LOCAL,
    SCORE_EVT_SET_REMOTE,
    SCORE_EVT_SHUTDOWN
} ScoreEventType;

typedef struct ScoreEvent {
    ScoreEventType type;
    int score;
    char difficulty;
    char initials[4];
    HighScore remote[HIGH_SCORE_REMOTE_COUNT];
    int remote_count;
    SDL_sem *done; // used to signal completion for synchronous requests
} ScoreEvent;

struct ScoreService {
    SDL_Thread *thread;
    SDL_mutex *queue_mutex;
    SDL_cond *queue_cond;
    SDL_mutex *data_mutex;
    SDL_mutex *lifetime_mutex;
    SDL_cond *lifetime_cond;
    ScoreEvent queue[32];
    int head;
    int tail;
    SDL_atomic_t running;
    int stopping;
    int sync_refs;

    HighScore local[HIGH_SCORE_LOCAL_COUNT];
    HighScore remote[HIGH_SCORE_REMOTE_COUNT];
    HighScore display[HIGH_SCORE_COUNT];
    int remote_count;
    char install_id[HIGH_SCORE_INSTALL_ID_MAX + 1];
};

static void build_display(ScoreService *svc) {
    highscores_build_display(svc->local,
                             svc->remote,
                             svc->remote_count,
                             svc->display);
}

static void load_or_default(ScoreService *svc) {
    highscores_set_defaults(svc->local, "---");
    highscores_set_defaults(svc->remote, "---");
    svc->remote_count = 0;
    svc->install_id[0] = '\0';
    highscores_load_all(svc->local,
                        svc->remote,
                        &svc->remote_count,
                        svc->install_id,
                        sizeof(svc->install_id));
    if (!highscores_install_id_valid(svc->install_id)) {
        if (highscores_generate_install_id(svc->install_id, sizeof(svc->install_id))) {
            highscores_save_all(svc->local, svc->remote, svc->remote_count, svc->install_id);
        } else {
            svc->install_id[0] = '\0';
        }
    }
    build_display(svc);
}

static bool service_accepting_events(ScoreService *svc) {
    if (!svc) return false;
    SDL_LockMutex(svc->lifetime_mutex);
    int stopping = svc->stopping;
    SDL_UnlockMutex(svc->lifetime_mutex);
    if (stopping) return false;
    return SDL_AtomicGet(&svc->running) != 0;
}

static bool enqueue_event(ScoreService *svc, const ScoreEvent *evt, bool wait) {
    SDL_sem *sem = NULL;
    ScoreEvent copy = *evt;
    if (wait) {
        sem = SDL_CreateSemaphore(0);
        if (!sem) return false;
        copy.done = sem;
    }

    SDL_LockMutex(svc->queue_mutex);
    int next_tail = (svc->tail + 1) % (int)(sizeof(svc->queue) / sizeof(svc->queue[0]));
    if (next_tail == svc->head) {
        SDL_UnlockMutex(svc->queue_mutex);
        if (sem) SDL_DestroySemaphore(sem);
        return false; // queue full
    }
    svc->queue[svc->tail] = copy;
    svc->tail = next_tail;
    SDL_CondSignal(svc->queue_cond);
    SDL_UnlockMutex(svc->queue_mutex);

    if (sem) {
        SDL_SemWait(sem);
        SDL_DestroySemaphore(sem);
    }
    return true;
}

static ScoreEvent *pop_event(ScoreService *svc, ScoreEvent *out_evt) {
    SDL_LockMutex(svc->queue_mutex);
    while (SDL_AtomicGet(&svc->running) && svc->head == svc->tail) {
        SDL_CondWait(svc->queue_cond, svc->queue_mutex);
    }
    if (!SDL_AtomicGet(&svc->running)) {
        SDL_UnlockMutex(svc->queue_mutex);
        return NULL;
    }
    *out_evt = svc->queue[svc->head];
    svc->head = (svc->head + 1) % (int)(sizeof(svc->queue) / sizeof(svc->queue[0]));
    SDL_UnlockMutex(svc->queue_mutex);
    return out_evt;
}

static void signal_done(const ScoreEvent *evt) {
    if (evt->done) SDL_SemPost(evt->done);
}

static void handle_insert_local(ScoreService *svc, const ScoreEvent *evt) {
    highscores_insert(svc->local, evt->score, evt->difficulty, evt->initials);
    build_display(svc);
    highscores_save_all(svc->local, svc->remote, svc->remote_count, svc->install_id);
}

static void handle_set_remote(ScoreService *svc, const ScoreEvent *evt) {
    int requested = evt->remote_count;
    if (requested < 0) requested = 0;
    if (requested > HIGH_SCORE_REMOTE_COUNT) requested = HIGH_SCORE_REMOTE_COUNT;

    int unique_count = 0;
    for (int i = 0; i < requested && unique_count < HIGH_SCORE_REMOTE_COUNT; ++i) {
        HighScore hs = evt->remote[i];
        hs.origin = HIGH_SCORE_ORIGIN_REMOTE;
        if (hs.score <= 0) continue;
        if (highscores_contains(svc->remote, unique_count, &hs)) {
            continue; // discard duplicate triplets
        }
        svc->remote[unique_count++] = hs;
    }
    svc->remote_count = unique_count;

    for (int i = unique_count; i < HIGH_SCORE_REMOTE_COUNT; ++i) {
        svc->remote[i].score = 0;
        svc->remote[i].difficulty = '-';
        svc->remote[i].origin = HIGH_SCORE_ORIGIN_REMOTE;
        svc->remote[i].initials[0] = svc->remote[i].initials[1] = svc->remote[i].initials[2] = '-';
        svc->remote[i].initials[3] = '\0';
    }
    build_display(svc);
    highscores_save_all(svc->local, svc->remote, svc->remote_count, svc->install_id);
}

static int score_thread_main(void *userdata) {
    ScoreService *svc = (ScoreService *)userdata;

    ScoreEvent evt;
    while (SDL_AtomicGet(&svc->running) && pop_event(svc, &evt)) {
        SDL_LockMutex(svc->data_mutex);
        if (evt.type == SCORE_EVT_INSERT_LOCAL) {
            handle_insert_local(svc, &evt);
        } else if (evt.type == SCORE_EVT_SET_REMOTE) {
            handle_set_remote(svc, &evt);
        } else if (evt.type == SCORE_EVT_SHUTDOWN) {
            SDL_AtomicSet(&svc->running, 0);
        }
        SDL_UnlockMutex(svc->data_mutex);
        signal_done(&evt);
    }

    return 0;
}

bool score_service_start(ScoreService **out_service) {
    if (!out_service) return false;
    ScoreService *svc = (ScoreService *)SDL_calloc(1, sizeof(ScoreService));
    if (!svc) return false;

    svc->queue_mutex = SDL_CreateMutex();
    svc->queue_cond = SDL_CreateCond();
    svc->data_mutex = SDL_CreateMutex();
    svc->lifetime_mutex = SDL_CreateMutex();
    svc->lifetime_cond = SDL_CreateCond();
    if (!svc->queue_mutex || !svc->queue_cond || !svc->data_mutex || !svc->lifetime_mutex || !svc->lifetime_cond) {
        score_service_stop(svc);
        return false;
    }

    SDL_LockMutex(svc->data_mutex);
    load_or_default(svc);
    SDL_UnlockMutex(svc->data_mutex);

    SDL_AtomicSet(&svc->running, 1);
    svc->stopping = 0;
    svc->sync_refs = 0;
    svc->thread = SDL_CreateThread(score_thread_main, "score_thread", svc);
    if (!svc->thread) {
        score_service_stop(svc);
        return false;
    }

    *out_service = svc;
    return true;
}

void score_service_stop(ScoreService *svc) {
    if (!svc) return;

    if (svc->lifetime_mutex) {
        SDL_LockMutex(svc->lifetime_mutex);
        svc->stopping = 1;
        SDL_UnlockMutex(svc->lifetime_mutex);
    } else {
        svc->stopping = 1;
    }

    if (svc->thread) {
        if (SDL_AtomicGet(&svc->running)) {
            ScoreEvent evt = {.type = SCORE_EVT_SHUTDOWN, .done = NULL};
            enqueue_event(svc, &evt, true);
        }
        SDL_WaitThread(svc->thread, NULL);
    }

    if (svc->lifetime_mutex && svc->lifetime_cond) {
        SDL_LockMutex(svc->lifetime_mutex);
        while (svc->sync_refs > 0) {
            SDL_CondWait(svc->lifetime_cond, svc->lifetime_mutex);
        }
        SDL_UnlockMutex(svc->lifetime_mutex);
    }

    if (svc->queue_mutex) SDL_DestroyMutex(svc->queue_mutex);
    if (svc->queue_cond) SDL_DestroyCond(svc->queue_cond);
    if (svc->data_mutex) SDL_DestroyMutex(svc->data_mutex);
    if (svc->lifetime_cond) SDL_DestroyCond(svc->lifetime_cond);
    if (svc->lifetime_mutex) SDL_DestroyMutex(svc->lifetime_mutex);
    SDL_free(svc);
}

bool score_service_copy_display(ScoreService *svc, HighScore *out_display, int *out_remote_count) {
    if (!svc || !out_display) return false;
    SDL_LockMutex(svc->data_mutex);
    memcpy(out_display, svc->display, sizeof(svc->display));
    if (out_remote_count) *out_remote_count = svc->remote_count;
    SDL_UnlockMutex(svc->data_mutex);
    return true;
}

bool score_service_copy_local(ScoreService *svc, HighScore *out_local, int *out_count) {
    if (!svc || !out_local) return false;
    SDL_LockMutex(svc->data_mutex);
    memcpy(out_local, svc->local, sizeof(svc->local));
    if (out_count) *out_count = HIGH_SCORE_LOCAL_COUNT;
    SDL_UnlockMutex(svc->data_mutex);
    return true;
}

bool score_service_get_install_id(ScoreService *svc, char *out_install_id, size_t out_len) {
    if (!svc || !out_install_id || out_len == 0) return false;
    SDL_LockMutex(svc->data_mutex);
    bool ok = false;
    if (svc->install_id[0] != '\0') {
        strncpy(out_install_id, svc->install_id, out_len - 1);
        out_install_id[out_len - 1] = '\0';
        ok = true;
    } else {
        out_install_id[0] = '\0';
    }
    SDL_UnlockMutex(svc->data_mutex);
    return ok;
}

bool score_service_sync_acquire(ScoreService *svc) {
    if (!svc) return false;
    SDL_LockMutex(svc->lifetime_mutex);
    if (svc->stopping) {
        SDL_UnlockMutex(svc->lifetime_mutex);
        return false;
    }
    svc->sync_refs++;
    SDL_UnlockMutex(svc->lifetime_mutex);
    return true;
}

void score_service_sync_release(ScoreService *svc) {
    if (!svc) return;
    SDL_LockMutex(svc->lifetime_mutex);
    if (svc->sync_refs > 0) {
        svc->sync_refs--;
    }
    SDL_CondSignal(svc->lifetime_cond);
    SDL_UnlockMutex(svc->lifetime_mutex);
}

bool score_service_submit_local(ScoreService *svc,
                                int score,
                                char difficulty,
                                const char *initials,
                                bool wait) {
    if (!svc || !service_accepting_events(svc)) return false;
    ScoreEvent evt = {.type = SCORE_EVT_INSERT_LOCAL, .score = score, .difficulty = difficulty, .done = NULL};
    memset(evt.initials, 0, sizeof(evt.initials));
    if (initials) {
        strncpy(evt.initials, initials, sizeof(evt.initials) - 1);
    }
    return enqueue_event(svc, &evt, wait);
}

bool score_service_submit_remote(ScoreService *svc,
                                 const HighScore *remote,
                                 int remote_count,
                                 bool wait) {
    if (!svc || !service_accepting_events(svc)) return false;
    ScoreEvent evt = {.type = SCORE_EVT_SET_REMOTE, .remote_count = remote_count, .done = NULL};
    for (int i = 0; i < HIGH_SCORE_REMOTE_COUNT; ++i) {
        if (remote && i < remote_count) {
            evt.remote[i] = remote[i];
        } else {
            evt.remote[i].score = 0;
            evt.remote[i].difficulty = '-';
            evt.remote[i].origin = HIGH_SCORE_ORIGIN_REMOTE;
            evt.remote[i].initials[0] = evt.remote[i].initials[1] = evt.remote[i].initials[2] = '-';
            evt.remote[i].initials[3] = '\0';
        }
    }
    return enqueue_event(svc, &evt, wait);
}
