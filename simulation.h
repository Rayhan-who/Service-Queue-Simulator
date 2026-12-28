/* simulation.h
 * Data structures and the simulation engine for the service queue simulator.
 */
#ifndef SIMULATION_H
#define SIMULATION_H

#define MAX_CUSTOMERS 2000
#define MAX_SERVERS 10
#define MAX_EVENTS (2 * MAX_CUSTOMERS + 10)

/* queue disciplines */
#define FIFO 0
#define SJF 1
#define PRIORITY 2

/* event types. A departure happens before an arrival at the same instant,
   so that a customer arriving exactly when a server finishes does not wait. */
#define EVENT_DEPARTURE 0
#define EVENT_ARRIVAL 1

struct Customer {
    int id;
    double arrivalTime;
    double serviceTime;
    int priority;        /* 1 is the most important, 5 the least */
    double startTime;
    double completionTime;
    double waitTime;
    int server;          /* which counter served this customer, -1 if not served */
    int served;
};

/* The waiting line. FIFO uses it as a circular queue so the space of
   customers that already left gets reused. SJF and PRIORITY use the same
   array as a min heap instead (front stays 0 in that case). */
struct Queue {
    int items[MAX_CUSTOMERS];   /* customer positions, not whole customers */
    int front;
    int count;
    int discipline;
};

/* The service history. Last served customer comes out first. */
struct Stack {
    int items[MAX_CUSTOMERS];
    int top;
};

struct Event {
    double time;
    int type;
    int customer;
    int server;
};

/* Min heap of events, ordered by time, then by type, then by customer id. */
struct EventList {
    struct Event items[MAX_EVENTS];
    int count;
};

struct Simulation {
    struct Customer customers[MAX_CUSTOMERS];
    int customerCount;

    int servers;                 /* how many counters are open */
    int serverBusy[MAX_SERVERS];
    double serverBusyTime[MAX_SERVERS];

    struct Queue line;
    struct Stack history;
    struct EventList events;

    double clock;
    double startClock;           /* the time the first customer walked in */
    double lastEventTime;
    int busyServers;
    int running;                 /* 1 once the run has started */
    int finished;

    /* statistics */
    int servedCount;
    double totalWait;
    double totalService;
    double maxWait;
    double maxService;
    int maxQueueLength;
    double areaQueue;            /* integral of the queue length over time */
    double areaSystem;           /* integral of the number in the system */

    /* remembered only when the customers were generated randomly, so that
       the results can be compared against the queueing theory formulas */
    int generated;
    double genLambda;
    double genMu;
};

/* queue */
void queue_init(struct Queue *q, int discipline);
int queue_empty(const struct Queue *q);
int queue_size(const struct Queue *q);
int queue_push(struct Queue *q, const struct Customer *all, int index);
int queue_pop(struct Queue *q, const struct Customer *all);

/* stack */
void stack_init(struct Stack *s);
int stack_empty(const struct Stack *s);
int stack_push(struct Stack *s, int index);
int stack_pop(struct Stack *s);

/* events */
void events_init(struct EventList *e);
int events_push(struct EventList *e, double time, int type, int customer, int server);
int events_pop(struct EventList *e, struct Event *out);

/* random numbers, written here so a seed gives the same run on every machine */
void sim_seed(unsigned long long seed);
double rng_uniform(void);
double rng_exponential(double mean);

/* simulation */
void sim_init(struct Simulation *s);
void sim_reset(struct Simulation *s);
void sim_clear_run(struct Simulation *s);
int sim_add_customer(struct Simulation *s, double arrival, double service, int priority);
void sim_generate(struct Simulation *s, int n, double lambda, double mu, unsigned long long seed);
void sim_sort_by_arrival(struct Simulation *s);
void sim_start(struct Simulation *s);
int sim_step(struct Simulation *s, struct Event *done);
void sim_run(struct Simulation *s);

/* results */
double sim_avg_wait(const struct Simulation *s);
double sim_avg_service(const struct Simulation *s);
double sim_avg_system_time(const struct Simulation *s);
double sim_avg_queue_length(const struct Simulation *s);
double sim_avg_in_system(const struct Simulation *s);
double sim_utilisation(const struct Simulation *s);
double sim_total_idle(const struct Simulation *s);
double sim_throughput(const struct Simulation *s);

/* the M/M/c formulas, for checking the simulation against theory */
double theory_erlang_c(int servers, double lambda, double mu);
double theory_lq(int servers, double lambda, double mu);
double theory_wq(int servers, double lambda, double mu);

/* files */
int sim_save_scenario(const struct Simulation *s, const char *path);
int sim_load_scenario(struct Simulation *s, const char *path);
int sim_export_csv(const struct Simulation *s, const char *path);

#endif
