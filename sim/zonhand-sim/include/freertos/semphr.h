#pragma once
#include "FreeRTOS.h"
#include <pthread.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sim_sem_s {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int count;
} sim_sem_t;

static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) {
    sim_sem_t *s = (sim_sem_t *)malloc(sizeof(sim_sem_t));
    if (!s) return NULL;
    pthread_mutex_init(&s->mu, NULL);
    pthread_cond_init(&s->cv, NULL);
    s->count = 1;
    return (SemaphoreHandle_t)s;
}

static inline SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    sim_sem_t *s = (sim_sem_t *)malloc(sizeof(sim_sem_t));
    if (!s) return NULL;
    pthread_mutex_init(&s->mu, NULL);
    pthread_cond_init(&s->cv, NULL);
    s->count = 0;
    return (SemaphoreHandle_t)s;
}

static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t block_time) {
    if (!sem) return pdFALSE;
    sim_sem_t *s = (sim_sem_t *)sem;
    pthread_mutex_lock(&s->mu);
    if (block_time == 0) {
        BaseType_t ok = s->count > 0 ? (s->count = 0, pdTRUE) : pdFALSE;
        pthread_mutex_unlock(&s->mu);
        return ok;
    }
    while (s->count == 0) {
        pthread_cond_wait(&s->cv, &s->mu);
    }
    s->count = 0;
    pthread_mutex_unlock(&s->mu);
    return pdTRUE;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t sem) {
    if (!sem) return pdFALSE;
    sim_sem_t *s = (sim_sem_t *)sem;
    pthread_mutex_lock(&s->mu);
    s->count = 1;
    pthread_cond_signal(&s->cv);
    pthread_mutex_unlock(&s->mu);
    return pdTRUE;
}

static inline void vSemaphoreDelete(SemaphoreHandle_t sem) {
    if (!sem) return;
    sim_sem_t *s = (sim_sem_t *)sem;
    pthread_cond_destroy(&s->cv);
    pthread_mutex_destroy(&s->mu);
    free(s);
}

#ifdef __cplusplus
}
#endif
