#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define N_EVENTS 5

/* Произвольные "несериализуемые" данные события. */
typedef struct {
    int id;
    char text[64];
} Payload;

typedef struct {
    int id;
    Payload *payload;   /* передаём указатель, а не копию */
} Event;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;

    Event *data;
    int ready;          /* предикат: событие готово к обработке */
    int stop;           /* пора завершать потребителя */
} Monitor;

static void monitor_init(Monitor *m)
{
    pthread_mutex_init(&m->mutex, NULL);
    pthread_cond_init(&m->cond, NULL);
    m->data = NULL;
    m->ready = 0;
    m->stop = 0;
}

static void monitor_destroy(Monitor *m)
{
    pthread_mutex_destroy(&m->mutex);
    pthread_cond_destroy(&m->cond);
}

static void *producer(void *arg)
{
    Monitor *m = (Monitor *)arg;

    for (int i = 1; i <= N_EVENTS; ++i) {
        sleep(1); /* задержка 1 секунда */

        Event *e = malloc(sizeof(*e));
        Payload *p = malloc(sizeof(*p));
        if (!e || !p) {
            perror("malloc");
            free(e);
            free(p);
            break;
        }

        e->id = i;
        p->id = i;
        snprintf(p->text, sizeof(p->text), "данные события %d", i);
        e->payload = p;

        pthread_mutex_lock(&m->mutex);

        /* Ждём, пока потребитель заберёт предыдущее событие.
           Это гарантирует чередование сообщений. */
        while (m->ready && !m->stop) {
            pthread_cond_wait(&m->cond, &m->mutex);
        }

        if (m->stop) {
            pthread_mutex_unlock(&m->mutex);
            free(p);
            free(e);
            break;
        }

        m->data = e;
        m->ready = 1;

        printf("Поставщик: событие %d отправлено\n", e->id);
        fflush(stdout);

        pthread_cond_signal(&m->cond);
        pthread_mutex_unlock(&m->mutex);
    }

    return NULL;
}

static void *consumer(void *arg)
{
    Monitor *m = (Monitor *)arg;

    for (;;) {
        pthread_mutex_lock(&m->mutex);

        /* Проверка в цикле обязательна:
           возможны ложные пробуждения и сигнал до wait(). */
        while (!m->ready && !m->stop) {
            pthread_cond_wait(&m->cond, &m->mutex);
        }

        if (!m->ready && m->stop) {
            pthread_mutex_unlock(&m->mutex);
            break;
        }

        Event *e = m->data;
        m->data = NULL;
        m->ready = 0;

        /* Печатаем под мьютексом, чтобы порядок сообщений
           "отправлено / обработано" не нарушался. */
        printf("Потребитель: событие %d обработано\n", e->id);
        fflush(stdout);

        /* Будим поставщика: место свободно. */
        pthread_cond_signal(&m->cond);

        pthread_mutex_unlock(&m->mutex);

        /* Обработка вне критической секции.
           Данные не сериализуются — работаем с указателем. */
        free(e->payload);
        free(e);
    }

    return NULL;
}

int main(void)
{
    Monitor m;
    pthread_t tp, tc;

    monitor_init(&m);

    pthread_create(&tc, NULL, consumer, &m);
    pthread_create(&tp, NULL, producer, &m);

    pthread_join(tp, NULL);

    /* Поставщик закончил. Разрешаем потребителю выйти,
       если он ждёт. */
    pthread_mutex_lock(&m.mutex);
    m.stop = 1;
    pthread_cond_broadcast(&m.cond);
    pthread_mutex_unlock(&m.mutex);

    pthread_join(tc, NULL);

    monitor_destroy(&m);
    return 0;
}