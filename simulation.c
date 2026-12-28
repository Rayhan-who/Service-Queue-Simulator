/* simulation.c
 * The data structures and the event driven engine.
 *
 * The original version of this project served customers one by one from a
 * plain array queue, and the clock only moved when you pressed "serve". This
 * version keeps an event list instead, so arrivals and departures happen in
 * the right order and more than one counter can be open at the same time.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "simulation.h"

/* ---------------- the waiting line ---------------- */

void queue_init(struct Queue *q, int discipline) {
    q->front = 0;
    q->count = 0;
    q->discipline = discipline;
}

int queue_empty(const struct Queue *q) {
    return q->count == 0;
}

int queue_size(const struct Queue *q) {
    return q->count;
}

/* Is customer a served before customer b? Only used by the heap. */
static int comes_first(const struct Customer *a, const struct Customer *b, int discipline) {
    if (discipline == SJF) {
        if (a->serviceTime < b->serviceTime) return 1;
        if (a->serviceTime > b->serviceTime) return 0;
    } else if (discipline == PRIORITY) {
        if (a->priority < b->priority) return 1;
        if (a->priority > b->priority) return 0;
    }
    /* same key, so the one who got here first goes first */
    if (a->arrivalTime < b->arrivalTime) return 1;
    if (a->arrivalTime > b->arrivalTime) return 0;
    return a->id < b->id;
}

int queue_push(struct Queue *q, const struct Customer *all, int index) {
    if (q->count >= MAX_CUSTOMERS) {
        return 0;
    }

    if (q->discipline == FIFO) {
        int slot = (q->front + q->count) % MAX_CUSTOMERS;
        q->items[slot] = index;
        q->count++;
        return 1;
    }

    /* heap: put it at the end and bubble it up */
    q->items[q->count] = index;
    q->count++;
    int i = q->count - 1;
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (comes_first(&all[q->items[i]], &all[q->items[parent]], q->discipline)) {
            int t = q->items[i];
            q->items[i] = q->items[parent];
            q->items[parent] = t;
            i = parent;
        } else {
            break;
        }
    }
    return 1;
}

int queue_pop(struct Queue *q, const struct Customer *all) {
    if (q->count == 0) {
        return -1;
    }

    if (q->discipline == FIFO) {
        int index = q->items[q->front];
        q->front = (q->front + 1) % MAX_CUSTOMERS;
        q->count--;
        return index;
    }

    int index = q->items[0];
    q->items[0] = q->items[q->count - 1];
    q->count--;

    int i = 0;
    while (1) {
        int left = 2 * i + 1;
        int right = 2 * i + 2;
        int best = i;
        if (left < q->count && comes_first(&all[q->items[left]], &all[q->items[best]], q->discipline)) {
            best = left;
        }
        if (right < q->count && comes_first(&all[q->items[right]], &all[q->items[best]], q->discipline)) {
            best = right;
        }
        if (best == i) break;
        int t = q->items[i];
        q->items[i] = q->items[best];
        q->items[best] = t;
        i = best;
    }
    return index;
}

/* ---------------- the service history ---------------- */

void stack_init(struct Stack *s) {
    s->top = -1;
}

int stack_empty(const struct Stack *s) {
    return s->top == -1;
}

int stack_push(struct Stack *s, int index) {
    if (s->top >= MAX_CUSTOMERS - 1) {
        return 0;
    }
    s->items[++s->top] = index;
    return 1;
}

int stack_pop(struct Stack *s) {
    if (s->top == -1) {
        return -1;
    }
    return s->items[s->top--];
}

/* ---------------- the event list ---------------- */

void events_init(struct EventList *e) {
    e->count = 0;
}

/* Earlier time first. At the same time a departure is handled before an
   arrival, so a counter that frees up at that instant can be used. */
static int event_before(const struct Event *a, const struct Event *b) {
    if (a->time < b->time) return 1;
    if (a->time > b->time) return 0;
    if (a->type != b->type) return a->type < b->type;
    return a->customer < b->customer;
}

int events_push(struct EventList *e, double time, int type, int customer, int server) {
    if (e->count >= MAX_EVENTS) {
        return 0;
    }
    struct Event ev;
    ev.time = time;
    ev.type = type;
    ev.customer = customer;
    ev.server = server;

    e->items[e->count] = ev;
    e->count++;
    int i = e->count - 1;
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (event_before(&e->items[i], &e->items[parent])) {
            struct Event t = e->items[i];
            e->items[i] = e->items[parent];
            e->items[parent] = t;
            i = parent;
        } else {
            break;
        }
    }
    return 1;
}

int events_pop(struct EventList *e, struct Event *out) {
    if (e->count == 0) {
        return 0;
    }
    *out = e->items[0];
    e->items[0] = e->items[e->count - 1];
    e->count--;

    int i = 0;
    while (1) {
        int left = 2 * i + 1;
        int right = 2 * i + 2;
        int best = i;
        if (left < e->count && event_before(&e->items[left], &e->items[best])) best = left;
        if (right < e->count && event_before(&e->items[right], &e->items[best])) best = right;
        if (best == i) break;
        struct Event t = e->items[i];
        e->items[i] = e->items[best];
        e->items[best] = t;
        i = best;
    }
    return 1;
}

/* ---------------- random numbers ---------------- */
/* rand() gives different results on different compilers, which would make the
   saved results impossible to check, so the generator is written out here. */

static unsigned long long rngState = 1;

void sim_seed(unsigned long long seed) {
    rngState = seed ? seed : 1;
}

double rng_uniform(void) {
    rngState = rngState * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)(rngState >> 11) / 9007199254740992.0;   /* 2 to the power 53 */
}

double rng_exponential(double mean) {
    double u = 1.0 - rng_uniform();     /* keeps u above zero so log works */
    return -mean * log(u);
}

/* ---------------- setting up ---------------- */

void sim_init(struct Simulation *s) {
    memset(s, 0, sizeof(*s));
    s->servers = 1;
    queue_init(&s->line, FIFO);
    stack_init(&s->history);
    events_init(&s->events);
}

/* Clears the run but keeps the customers, the counters and the discipline,
   so the same scenario can be run again with different settings. */
void sim_clear_run(struct Simulation *s) {
    int i;
    queue_init(&s->line, s->line.discipline);
    stack_init(&s->history);
    events_init(&s->events);

    for (i = 0; i < MAX_SERVERS; i++) {
        s->serverBusy[i] = 0;
        s->serverBusyTime[i] = 0.0;
    }
    for (i = 0; i < s->customerCount; i++) {
        s->customers[i].startTime = 0.0;
        s->customers[i].completionTime = 0.0;
        s->customers[i].waitTime = 0.0;
        s->customers[i].server = -1;
        s->customers[i].served = 0;
    }

    s->clock = 0.0;
    s->startClock = 0.0;
    s->lastEventTime = 0.0;
    s->busyServers = 0;
    s->running = 0;
    s->finished = 0;
    s->servedCount = 0;
    s->totalWait = 0.0;
    s->totalService = 0.0;
    s->maxWait = 0.0;
    s->maxService = 0.0;
    s->maxQueueLength = 0;
    s->areaQueue = 0.0;
    s->areaSystem = 0.0;
}

void sim_reset(struct Simulation *s) {
    int servers = s->servers;
    int discipline = s->line.discipline;
    sim_init(s);
    s->servers = servers;
    queue_init(&s->line, discipline);
}

int sim_add_customer(struct Simulation *s, double arrival, double service, int priority) {
    if (s->customerCount >= MAX_CUSTOMERS) {
        return 0;
    }
    struct Customer *c = &s->customers[s->customerCount];
    c->id = s->customerCount + 1;
    c->arrivalTime = arrival;
    c->serviceTime = service;
    c->priority = priority;
    c->startTime = 0.0;
    c->completionTime = 0.0;
    c->waitTime = 0.0;
    c->server = -1;
    c->served = 0;
    s->customerCount++;

    /* the run has to start again now that the scenario changed */
    sim_clear_run(s);
    return 1;
}

void sim_generate(struct Simulation *s, int n, double lambda, double mu, unsigned long long seed) {
    int i;
    double t = 0.0;

    s->customerCount = 0;
    sim_seed(seed);

    for (i = 0; i < n && i < MAX_CUSTOMERS; i++) {
        t += rng_exponential(1.0 / lambda);
        double service = rng_exponential(1.0 / mu);
        int priority = 1 + (int)(rng_uniform() * 5.0);
        if (priority > 5) priority = 5;
        sim_add_customer(s, t, service, priority);
    }

    s->generated = 1;
    s->genLambda = lambda;
    s->genMu = mu;
}

void sim_sort_by_arrival(struct Simulation *s) {
    int i, j;
    /* insertion sort, the scenarios are small */
    for (i = 1; i < s->customerCount; i++) {
        struct Customer key = s->customers[i];
        j = i - 1;
        while (j >= 0 && (s->customers[j].arrivalTime > key.arrivalTime ||
                          (s->customers[j].arrivalTime == key.arrivalTime &&
                           s->customers[j].id > key.id))) {
            s->customers[j + 1] = s->customers[j];
            j--;
        }
        s->customers[j + 1] = key;
    }
}

/* ---------------- running ---------------- */

static int find_free_server(const struct Simulation *s) {
    int i;
    for (i = 0; i < s->servers; i++) {
        if (!s->serverBusy[i]) return i;
    }
    return -1;
}

static void start_service(struct Simulation *s, int index, int server) {
    struct Customer *c = &s->customers[index];
    c->server = server;
    c->startTime = s->clock;
    c->waitTime = s->clock - c->arrivalTime;
    c->completionTime = s->clock + c->serviceTime;

    s->serverBusy[server] = 1;
    s->serverBusyTime[server] += c->serviceTime;
    s->busyServers++;

    events_push(&s->events, c->completionTime, EVENT_DEPARTURE, index, server);
}

void sim_start(struct Simulation *s) {
    int i;
    sim_clear_run(s);
    if (s->customerCount == 0) {
        s->finished = 1;
        return;
    }

    sim_sort_by_arrival(s);

    /* the clock starts when the first customer walks in */
    s->clock = s->customers[0].arrivalTime;
    s->startClock = s->clock;
    s->lastEventTime = s->clock;

    for (i = 0; i < s->customerCount; i++) {
        events_push(&s->events, s->customers[i].arrivalTime, EVENT_ARRIVAL, i, -1);
    }
    s->running = 1;
}

int sim_step(struct Simulation *s, struct Event *done) {
    struct Event ev;

    if (!s->running) {
        /* Starting again here once the run is over would reschedule every
           arrival and loop forever, so a finished run just reports that it
           has nothing left to do. */
        if (s->finished) {
            return 0;
        }
        sim_start(s);
    }
    if (!events_pop(&s->events, &ev)) {
        s->running = 0;
        s->finished = 1;
        return 0;
    }

    /* the line and the counters stayed as they were between the last event
       and this one, so the areas under those curves can be added up now */
    double dt = ev.time - s->lastEventTime;
    s->areaQueue += queue_size(&s->line) * dt;
    s->areaSystem += (queue_size(&s->line) + s->busyServers) * dt;
    s->clock = ev.time;
    s->lastEventTime = ev.time;

    if (ev.type == EVENT_ARRIVAL) {
        queue_push(&s->line, s->customers, ev.customer);
        int server = find_free_server(s);
        if (server >= 0) {
            /* a counter is free, so the line was empty and this customer is
               the only one in it. Straight to the counter. */
            int next = queue_pop(&s->line, s->customers);
            start_service(s, next, server);
        }
        if (queue_size(&s->line) > s->maxQueueLength) {
            s->maxQueueLength = queue_size(&s->line);
        }
    } else {
        struct Customer *c = &s->customers[ev.customer];
        c->served = 1;
        s->serverBusy[ev.server] = 0;
        s->busyServers--;

        s->servedCount++;
        s->totalWait += c->waitTime;
        s->totalService += c->serviceTime;
        if (c->waitTime > s->maxWait) s->maxWait = c->waitTime;
        if (c->serviceTime > s->maxService) s->maxService = c->serviceTime;
        stack_push(&s->history, ev.customer);

        if (!queue_empty(&s->line)) {
            int next = queue_pop(&s->line, s->customers);
            start_service(s, next, ev.server);
        }
    }

    if (done) *done = ev;
    if (s->events.count == 0) {
        s->running = 0;
        s->finished = 1;
    }
    return 1;
}

void sim_run(struct Simulation *s) {
    struct Event ev;
    sim_start(s);
    while (sim_step(s, &ev)) {
        /* keep going until the event list runs dry */
    }
}

/* ---------------- results ---------------- */

static double observed_time(const struct Simulation *s) {
    double t = s->clock - s->startClock;
    return t > 0.0 ? t : 0.0;
}

double sim_avg_wait(const struct Simulation *s) {
    if (s->servedCount == 0) return 0.0;
    return s->totalWait / s->servedCount;
}

double sim_avg_service(const struct Simulation *s) {
    if (s->servedCount == 0) return 0.0;
    return s->totalService / s->servedCount;
}

double sim_avg_system_time(const struct Simulation *s) {
    if (s->servedCount == 0) return 0.0;
    return (s->totalWait + s->totalService) / s->servedCount;
}

double sim_avg_queue_length(const struct Simulation *s) {
    double t = observed_time(s);
    if (t <= 0.0) return 0.0;
    return s->areaQueue / t;
}

double sim_avg_in_system(const struct Simulation *s) {
    double t = observed_time(s);
    if (t <= 0.0) return 0.0;
    return s->areaSystem / t;
}

double sim_utilisation(const struct Simulation *s) {
    double t = observed_time(s);
    if (t <= 0.0 || s->servers <= 0) return 0.0;
    return s->totalService / (t * s->servers);
}

double sim_total_idle(const struct Simulation *s) {
    double t = observed_time(s);
    double idle = t * s->servers - s->totalService;
    return idle > 0.0 ? idle : 0.0;
}

double sim_throughput(const struct Simulation *s) {
    double t = observed_time(s);
    if (t <= 0.0) return 0.0;
    return s->servedCount / t;
}

/* ---------------- queueing theory ---------------- */
/* M/M/c. With one counter these reduce to the usual M/M/1 formulas. */

static double factorial(int n) {
    double f = 1.0;
    int i;
    for (i = 2; i <= n; i++) f *= i;
    return f;
}

/* Erlang C: the chance that an arriving customer finds every counter busy
   and has to wait. Returns -1 when the queue is unstable. */
double theory_erlang_c(int servers, double lambda, double mu) {
    int k;
    double a, rho, sum, last, p0;

    if (servers <= 0 || lambda <= 0.0 || mu <= 0.0) return -1.0;
    a = lambda / mu;                 /* offered load */
    rho = a / servers;
    if (rho >= 1.0) return -1.0;     /* the line would grow forever */

    sum = 0.0;
    for (k = 0; k < servers; k++) {
        sum += pow(a, k) / factorial(k);
    }
    last = pow(a, servers) / (factorial(servers) * (1.0 - rho));
    p0 = 1.0 / (sum + last);
    return last * p0;
}

double theory_lq(int servers, double lambda, double mu) {
    double c = theory_erlang_c(servers, lambda, mu);
    double rho;
    if (c < 0.0) return -1.0;
    rho = lambda / (servers * mu);
    return c * rho / (1.0 - rho);
}

double theory_wq(int servers, double lambda, double mu) {
    double lq = theory_lq(servers, lambda, mu);
    if (lq < 0.0 || lambda <= 0.0) return -1.0;
    return lq / lambda;
}

/* ---------------- files ---------------- */

int sim_save_scenario(const struct Simulation *s, const char *path) {
    int i;
    FILE *f = fopen(path, "w");
    if (f == NULL) return 0;

    fprintf(f, "# arrival service priority\n");
    for (i = 0; i < s->customerCount; i++) {
        fprintf(f, "%.4f %.4f %d\n", s->customers[i].arrivalTime,
                s->customers[i].serviceTime, s->customers[i].priority);
    }
    fclose(f);
    return 1;
}

int sim_load_scenario(struct Simulation *s, const char *path) {
    char line[200];
    double arrival, service;
    int priority;
    int loaded = 0;

    FILE *f = fopen(path, "r");
    if (f == NULL) return -1;

    s->customerCount = 0;
    s->generated = 0;

    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (sscanf(line, "%lf %lf %d", &arrival, &service, &priority) == 3) {
            if (arrival < 0.0 || service <= 0.0) continue;
            if (priority < 1) priority = 1;
            if (priority > 5) priority = 5;
            if (sim_add_customer(s, arrival, service, priority)) loaded++;
        }
    }
    fclose(f);
    sim_sort_by_arrival(s);
    return loaded;
}

int sim_export_csv(const struct Simulation *s, const char *path) {
    int i;
    FILE *f = fopen(path, "w");
    if (f == NULL) return 0;

    fprintf(f, "id,arrival,service,priority,start,wait,completion,counter\n");
    for (i = 0; i < s->customerCount; i++) {
        const struct Customer *c = &s->customers[i];
        if (!c->served) continue;
        fprintf(f, "%d,%.4f,%.4f,%d,%.4f,%.4f,%.4f,%d\n", c->id, c->arrivalTime,
                c->serviceTime, c->priority, c->startTime, c->waitTime,
                c->completionTime, c->server + 1);
    }
    fclose(f);
    return 1;
}
