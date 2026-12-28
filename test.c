/* test.c
 * Self tests for the simulator. Build it with:
 *   gcc -std=c99 -Wall -o tests simulation.c test.c -lm
 * and run ./tests . It prints a line per check and exits with 1 if any failed.
 *
 * The expected numbers for the small scenarios were worked out on paper first.
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "simulation.h"

static int failures = 0;
static int checks = 0;

static void check(int ok, const char *what) {
    checks++;
    if (ok) {
        printf("  ok   %s\n", what);
    } else {
        printf("  FAIL %s\n", what);
        failures++;
    }
}

static void check_close(double got, double want, double tol, const char *what) {
    checks++;
    if (fabs(got - want) <= tol) {
        printf("  ok   %s (%.6f)\n", what, got);
    } else {
        printf("  FAIL %s: got %.6f, wanted %.6f\n", what, got, want);
        failures++;
    }
}

/* ---------------- the waiting line ---------------- */

static void test_circular_queue(void) {
    struct Queue q;
    struct Customer people[4];
    int i, round, popped, total = 0;

    printf("\n[circular queue]\n");
    for (i = 0; i < 4; i++) {
        people[i].id = i + 1;
        people[i].arrivalTime = i;
        people[i].serviceTime = 1;
        people[i].priority = 1;
    }

    queue_init(&q, FIFO);
    check(queue_empty(&q), "a new queue is empty");
    check(queue_pop(&q, people) == -1, "popping an empty queue gives -1");

    /* The old version used front and rear indexes that only moved forward, so
       after MAX_CUSTOMERS pushes it reported "full" even when the queue was
       empty. Going round the array many times proves the space is reused. */
    for (round = 0; round < 1000; round++) {
        for (i = 0; i < 4; i++) {
            if (!queue_push(&q, people, i)) {
                printf("  FAIL queue said full on round %d\n", round);
                failures++;
                checks++;
                return;
            }
            total++;
        }
        for (i = 0; i < 4; i++) {
            popped = queue_pop(&q, people);
            if (popped != i) {
                printf("  FAIL fifo order broke on round %d\n", round);
                failures++;
                checks++;
                return;
            }
        }
    }
    (void)total;
    checks++;
    printf("  ok   4000 pushes through a 2000 slot array still work\n");
    check(queue_empty(&q), "the queue is empty again at the end");
}

static void test_queue_order(void) {
    struct Queue q;
    struct Customer people[3];
    int i;

    printf("\n[queue disciplines]\n");
    /* same arrivals, different service times and priorities */
    for (i = 0; i < 3; i++) {
        people[i].id = i + 1;
        people[i].arrivalTime = i;
    }
    people[0].serviceTime = 10; people[0].priority = 3;
    people[1].serviceTime = 5;  people[1].priority = 5;
    people[2].serviceTime = 2;  people[2].priority = 1;

    queue_init(&q, FIFO);
    for (i = 0; i < 3; i++) queue_push(&q, people, i);
    check(queue_pop(&q, people) == 0 && queue_pop(&q, people) == 1 &&
          queue_pop(&q, people) == 2, "fifo comes out in arrival order");

    queue_init(&q, SJF);
    for (i = 0; i < 3; i++) queue_push(&q, people, i);
    check(queue_pop(&q, people) == 2 && queue_pop(&q, people) == 1 &&
          queue_pop(&q, people) == 0, "shortest job first comes out shortest first");

    queue_init(&q, PRIORITY);
    for (i = 0; i < 3; i++) queue_push(&q, people, i);
    check(queue_pop(&q, people) == 2 && queue_pop(&q, people) == 0 &&
          queue_pop(&q, people) == 1, "priority comes out most important first");

    /* equal keys fall back to who arrived first */
    people[0].serviceTime = 7; people[1].serviceTime = 7; people[2].serviceTime = 7;
    queue_init(&q, SJF);
    queue_push(&q, people, 2);
    queue_push(&q, people, 0);
    queue_push(&q, people, 1);
    check(queue_pop(&q, people) == 0 && queue_pop(&q, people) == 1 &&
          queue_pop(&q, people) == 2, "a tie is broken by arrival time");
}

static void test_stack(void) {
    struct Stack s;
    printf("\n[service history stack]\n");
    stack_init(&s);
    check(stack_empty(&s), "a new stack is empty");
    check(stack_pop(&s) == -1, "popping an empty stack gives -1");
    stack_push(&s, 7);
    stack_push(&s, 8);
    stack_push(&s, 9);
    check(stack_pop(&s) == 9 && stack_pop(&s) == 8 && stack_pop(&s) == 7,
          "the last one pushed comes out first");
    check(stack_empty(&s), "the stack is empty again");
}

static void test_event_order(void) {
    struct EventList e;
    struct Event ev;
    printf("\n[event list]\n");
    events_init(&e);
    check(events_pop(&e, &ev) == 0, "popping an empty event list gives nothing");

    events_push(&e, 5.0, EVENT_ARRIVAL, 3, -1);
    events_push(&e, 1.0, EVENT_ARRIVAL, 1, -1);
    events_push(&e, 9.0, EVENT_DEPARTURE, 2, 0);
    events_push(&e, 3.0, EVENT_DEPARTURE, 0, 0);
    events_pop(&e, &ev);
    check_close(ev.time, 1.0, 1e-12, "the earliest event comes out first");
    events_pop(&e, &ev);
    check_close(ev.time, 3.0, 1e-12, "then the next earliest");

    /* A customer who turns up exactly when a counter frees up should not have
       to wait, so a departure has to be handled before an arrival. */
    events_init(&e);
    events_push(&e, 4.0, EVENT_ARRIVAL, 1, -1);
    events_push(&e, 4.0, EVENT_DEPARTURE, 0, 0);
    events_pop(&e, &ev);
    check(ev.type == EVENT_DEPARTURE, "at the same instant the departure goes first");
}

/* ---------------- whole runs ---------------- */

/* One counter, first come first served.
 *   c1 arrives 0, needs 5  -> starts 0,  waits 0, leaves 5
 *   c2 arrives 1, needs 3  -> starts 5,  waits 4, leaves 8
 *   c3 arrives 10, needs 2 -> starts 10, waits 0, leaves 12
 * The counter sits idle from 8 to 10.
 */
static void test_single_counter(void) {
    static struct Simulation s;
    printf("\n[one counter, fifo]\n");
    sim_init(&s);
    s.servers = 1;
    queue_init(&s.line, FIFO);
    sim_add_customer(&s, 0.0, 5.0, 1);
    sim_add_customer(&s, 1.0, 3.0, 1);
    sim_add_customer(&s, 10.0, 2.0, 1);
    sim_run(&s);

    check(s.servedCount == 3, "all three were served");
    check_close(s.customers[0].waitTime, 0.0, 1e-12, "customer 1 did not wait");
    check_close(s.customers[1].waitTime, 4.0, 1e-12, "customer 2 waited 4");
    check_close(s.customers[2].waitTime, 0.0, 1e-12, "customer 3 did not wait");
    check_close(s.customers[2].completionTime, 12.0, 1e-12, "the last one left at 12");
    check_close(s.clock, 12.0, 1e-12, "the clock finished at 12");
    check_close(sim_avg_wait(&s), 4.0 / 3.0, 1e-12, "average wait is 4/3");
    check_close(sim_total_idle(&s), 2.0, 1e-12, "the counter was idle for 2");
    check_close(sim_utilisation(&s), 10.0 / 12.0, 1e-12, "utilisation is 10/12");
    check_close(sim_avg_in_system(&s), 14.0 / 12.0, 1e-12, "average in system is 14/12");
    check_close(sim_avg_queue_length(&s), 4.0 / 12.0, 1e-12, "average queue length is 4/12");
    check(s.maxQueueLength == 1, "the queue never got longer than 1");
    check(s.history.top == 2, "all three went on the history stack");
}

/* Two counters, three customers all turning up at time 0 needing 10 each.
 * Two go straight to a counter, the third waits 10.
 */
static void test_two_counters(void) {
    static struct Simulation s;
    printf("\n[two counters]\n");
    sim_init(&s);
    s.servers = 2;
    queue_init(&s.line, FIFO);
    sim_add_customer(&s, 0.0, 10.0, 1);
    sim_add_customer(&s, 0.0, 10.0, 1);
    sim_add_customer(&s, 0.0, 10.0, 1);
    sim_run(&s);

    check(s.servedCount == 3, "all three were served");
    check_close(s.customers[0].waitTime, 0.0, 1e-12, "the first did not wait");
    check_close(s.customers[1].waitTime, 0.0, 1e-12, "the second did not wait");
    check_close(s.customers[2].waitTime, 10.0, 1e-12, "the third waited 10");
    check(s.customers[0].server != s.customers[1].server,
          "the first two used different counters");
    check_close(s.clock, 20.0, 1e-12, "everything was done at 20");
    check_close(sim_utilisation(&s), 30.0 / 40.0, 1e-12, "utilisation is 30/40");
    check_close(sim_total_idle(&s), 10.0, 1e-12, "10 counter-time units went idle");
}

/* Shortest job first should let the short customer past the long one.
 *   c1 arrives 0 needs 10, c2 arrives 1 needs 5, c3 arrives 2 needs 2
 * fifo: waits 0, 9, 13  -> total 22
 * sjf : waits 0, 11, 8  -> total 19
 */
static void test_sjf_beats_fifo(void) {
    static struct Simulation s;
    double fifoTotal, sjfTotal;

    printf("\n[shortest job first]\n");
    sim_init(&s);
    s.servers = 1;
    queue_init(&s.line, FIFO);
    sim_add_customer(&s, 0.0, 10.0, 1);
    sim_add_customer(&s, 1.0, 5.0, 1);
    sim_add_customer(&s, 2.0, 2.0, 1);
    sim_run(&s);
    fifoTotal = s.totalWait;
    check_close(s.customers[1].waitTime, 9.0, 1e-12, "fifo: customer 2 waited 9");
    check_close(s.customers[2].waitTime, 13.0, 1e-12, "fifo: customer 3 waited 13");

    queue_init(&s.line, SJF);
    sim_run(&s);
    sjfTotal = s.totalWait;
    check_close(s.customers[2].waitTime, 8.0, 1e-12, "sjf: customer 3 only waited 8");
    check_close(s.customers[1].waitTime, 11.0, 1e-12, "sjf: customer 2 waited 11");
    check(sjfTotal < fifoTotal, "sjf gives a smaller total wait than fifo");
    check_close(s.clock, 17.0, 1e-12, "the clock still ends at 17 either way");
}

/* Priority should pull the important customer to the front. */
static void test_priority(void) {
    static struct Simulation s;
    printf("\n[priority]\n");
    sim_init(&s);
    s.servers = 1;
    queue_init(&s.line, PRIORITY);
    sim_add_customer(&s, 0.0, 10.0, 3);
    sim_add_customer(&s, 1.0, 5.0, 5);
    sim_add_customer(&s, 2.0, 5.0, 1);
    sim_run(&s);

    check_close(s.customers[2].startTime, 10.0, 1e-12, "the priority 1 customer went first");
    check_close(s.customers[1].startTime, 15.0, 1e-12, "the priority 5 customer went last");
}

/* Little's law is an identity here, not an approximation, so it has to hold
 * for any scenario at all. Same for the way idle time and utilisation relate.
 */
static void test_identities(void) {
    static struct Simulation s;
    int servers, discipline;

    printf("\n[identities that must always hold]\n");
    for (servers = 1; servers <= 3; servers++) {
        for (discipline = FIFO; discipline <= PRIORITY; discipline++) {
            double L, lambdaW, Lq, lambdaWq, T, idle, total;
            sim_init(&s);
            s.servers = servers;
            queue_init(&s.line, discipline);
            sim_generate(&s, 300, 0.9, 1.0, 12345);
            sim_run(&s);

            if (s.servedCount != 300) {
                printf("  FAIL only %d of 300 served (c=%d, d=%d)\n",
                       s.servedCount, servers, discipline);
                failures++;
                checks++;
                continue;
            }

            L = sim_avg_in_system(&s);
            lambdaW = sim_throughput(&s) * sim_avg_system_time(&s);
            Lq = sim_avg_queue_length(&s);
            lambdaWq = sim_throughput(&s) * sim_avg_wait(&s);
            T = s.clock - s.startClock;
            idle = sim_total_idle(&s);
            total = T * servers;

            if (fabs(L - lambdaW) > 1e-9 || fabs(Lq - lambdaWq) > 1e-9 ||
                fabs((total - idle) - s.totalService) > 1e-9 ||
                sim_utilisation(&s) > 1.0 || sim_avg_wait(&s) < 0.0) {
                printf("  FAIL identity broke at c=%d, d=%d\n", servers, discipline);
                failures++;
            } else {
                printf("  ok   c=%d, %-24s L=%.4f lambda*W=%.4f\n",
                       servers, discipline == FIFO ? "fifo" :
                       discipline == SJF ? "shortest job first" : "priority", L, lambdaW);
            }
            checks++;
        }
    }
}

/* Nobody can start before they arrive, and nobody can finish before they
 * start. Easy to get wrong once several counters are involved. */
static void test_no_time_travel(void) {
    static struct Simulation s;
    int i, bad = 0;

    printf("\n[nobody is served before they arrive]\n");
    sim_init(&s);
    s.servers = 3;
    queue_init(&s.line, SJF);
    sim_generate(&s, 500, 2.5, 1.0, 999);
    sim_run(&s);

    for (i = 0; i < s.customerCount; i++) {
        struct Customer *c = &s.customers[i];
        if (!c->served) { bad++; continue; }
        if (c->startTime < c->arrivalTime - 1e-12) bad++;
        if (c->waitTime < -1e-12) bad++;
        if (fabs(c->completionTime - (c->startTime + c->serviceTime)) > 1e-9) bad++;
        if (c->server < 0 || c->server >= s.servers) bad++;
    }
    check(bad == 0, "500 customers over 3 counters all make sense");
    check(s.servedCount == 500, "every one of them was served");
}

/* ---------------- the queueing theory formulas ---------------- */

static void test_theory(void) {
    printf("\n[M/M/c formulas]\n");
    /* M/M/1 with lambda 0.5 and mu 1: rho = 0.5, the chance of waiting is
       rho itself, Lq = rho^2/(1-rho) = 0.5 and Wq = rho/(mu-lambda) = 1 */
    check_close(theory_erlang_c(1, 0.5, 1.0), 0.5, 1e-12, "M/M/1 chance of waiting");
    check_close(theory_lq(1, 0.5, 1.0), 0.5, 1e-12, "M/M/1 queue length");
    check_close(theory_wq(1, 0.5, 1.0), 1.0, 1e-12, "M/M/1 waiting time");

    /* M/M/2 with lambda 1 and mu 1: a = 1, rho = 0.5, P0 = 1/3, so the
       chance of waiting is 1/3 and Lq is 1/3 as well */
    check_close(theory_erlang_c(2, 1.0, 1.0), 1.0 / 3.0, 1e-12, "M/M/2 chance of waiting");
    check_close(theory_lq(2, 1.0, 1.0), 1.0 / 3.0, 1e-12, "M/M/2 queue length");
    check_close(theory_wq(2, 1.0, 1.0), 1.0 / 3.0, 1e-12, "M/M/2 waiting time");

    /* an overloaded queue has no steady state */
    check(theory_lq(1, 1.5, 1.0) < 0.0, "rho above 1 is reported as unstable");
    check(theory_lq(2, 2.0, 1.0) < 0.0, "rho exactly 1 is reported as unstable");
    check(theory_erlang_c(1, 0.5, 0.0) < 0.0, "a zero service rate is rejected");

    /* more counters can only help. Both of these have to be stable first,
       because an unstable one comes back as -1 and would compare wrongly. */
    check(theory_wq(2, 1.5, 1.0) > 0.0 && theory_wq(3, 1.5, 1.0) > 0.0,
          "two and three counters are both stable at lambda 1.5");
    check(theory_wq(3, 1.5, 1.0) < theory_wq(2, 1.5, 1.0),
          "three counters beat two at the same load");
    check(theory_wq(4, 1.5, 1.0) < theory_wq(3, 1.5, 1.0),
          "and four beat three");
}

/* A long run should land near the theory it was generated from. */
static void test_simulation_matches_theory(void) {
    static struct Simulation s;
    double wq, theoryWq, lq, theoryLq;

    printf("\n[a long run against the theory]\n");
    sim_init(&s);
    s.servers = 1;
    queue_init(&s.line, FIFO);
    sim_generate(&s, 2000, 0.6, 1.0, 2024);
    sim_run(&s);

    wq = sim_avg_wait(&s);
    theoryWq = theory_wq(1, 0.6, 1.0);
    lq = sim_avg_queue_length(&s);
    theoryLq = theory_lq(1, 0.6, 1.0);

    printf("  simulated Wq %.4f against theory %.4f\n", wq, theoryWq);
    printf("  simulated Lq %.4f against theory %.4f\n", lq, theoryLq);
    check(fabs(wq - theoryWq) / theoryWq < 0.25, "the average wait is within 25% of theory");
    check(fabs(lq - theoryLq) / theoryLq < 0.25, "the queue length is within 25% of theory");
    check_close(sim_utilisation(&s), 0.6, 0.06, "utilisation lands near rho");
}

/* ---------------- random numbers and files ---------------- */

static void test_seed_is_repeatable(void) {
    static struct Simulation a, b;
    int i, same = 1;

    printf("\n[the same seed gives the same customers]\n");
    sim_init(&a);
    sim_init(&b);
    sim_generate(&a, 50, 1.0, 1.2, 777);
    sim_generate(&b, 50, 1.0, 1.2, 777);
    for (i = 0; i < 50; i++) {
        if (a.customers[i].arrivalTime != b.customers[i].arrivalTime) same = 0;
        if (a.customers[i].serviceTime != b.customers[i].serviceTime) same = 0;
    }
    check(same, "two runs with seed 777 are identical");

    sim_generate(&b, 50, 1.0, 1.2, 778);
    check(a.customers[10].arrivalTime != b.customers[10].arrivalTime,
          "a different seed gives different customers");

    /* arrivals have to come out sorted, they are a running total */
    same = 1;
    for (i = 1; i < 50; i++) {
        if (a.customers[i].arrivalTime < a.customers[i - 1].arrivalTime) same = 0;
    }
    check(same, "generated arrival times go forwards in time");
}

static void test_save_and_load(void) {
    static struct Simulation a, b;
    int i, loaded, same = 1;

    printf("\n[saving and loading a scenario]\n");
    sim_init(&a);
    sim_add_customer(&a, 0.0, 4.0, 2);
    sim_add_customer(&a, 3.5, 2.25, 1);
    sim_add_customer(&a, 7.0, 1.5, 5);
    check(sim_save_scenario(&a, "test_scenario.txt") == 1, "the scenario was written");

    sim_init(&b);
    loaded = sim_load_scenario(&b, "test_scenario.txt");
    check(loaded == 3, "three customers came back");
    for (i = 0; i < 3; i++) {
        if (fabs(a.customers[i].arrivalTime - b.customers[i].arrivalTime) > 1e-4) same = 0;
        if (fabs(a.customers[i].serviceTime - b.customers[i].serviceTime) > 1e-4) same = 0;
        if (a.customers[i].priority != b.customers[i].priority) same = 0;
    }
    check(same, "they came back with the same numbers");
    check(sim_load_scenario(&b, "no_such_file_here.txt") == -1,
          "a missing file is reported");
    remove("test_scenario.txt");

    /* the run should survive a trip through a file */
    sim_run(&a);
    sim_run(&b);
    check_close(b.totalWait, a.totalWait, 1e-4, "both give the same total wait");
}

static void test_csv_export(void) {
    static struct Simulation s;
    FILE *f;
    char line[300];
    int lines = 0;

    printf("\n[csv export]\n");
    sim_init(&s);
    s.servers = 1;
    sim_add_customer(&s, 0.0, 2.0, 1);
    sim_add_customer(&s, 1.0, 2.0, 1);
    sim_run(&s);
    check(sim_export_csv(&s, "test_out.csv") == 1, "the csv was written");

    f = fopen("test_out.csv", "r");
    check(f != NULL, "the csv can be opened again");
    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) lines++;
        fclose(f);
        check(lines == 3, "it has a header and two customers");
    }
    remove("test_out.csv");
}

static void test_empty_and_edges(void) {
    static struct Simulation s;

    printf("\n[empty and odd cases]\n");
    sim_init(&s);
    sim_run(&s);
    check(s.servedCount == 0, "running with nobody in the shop serves nobody");
    check_close(sim_avg_wait(&s), 0.0, 1e-12, "the average wait of nobody is 0");
    check_close(sim_utilisation(&s), 0.0, 1e-12, "utilisation with nobody is 0");
    check_close(sim_avg_queue_length(&s), 0.0, 1e-12, "the average queue of nobody is 0");

    /* one customer on their own */
    sim_init(&s);
    sim_add_customer(&s, 5.0, 3.0, 1);
    sim_run(&s);
    check(s.servedCount == 1, "a single customer gets served");
    check_close(s.customers[0].waitTime, 0.0, 1e-12, "and does not wait");
    check_close(sim_utilisation(&s), 1.0, 1e-12, "the counter was busy the whole time");
    check_close(sim_total_idle(&s), 0.0, 1e-12, "so there was no idle time");

    /* a reset should put everything back */
    sim_reset(&s);
    check(s.customerCount == 0 && s.servedCount == 0 && s.clock == 0.0,
          "reset clears the customers and the clock");
    check(stack_empty(&s.history) && queue_empty(&s.line), "and empties the queue and stack");

    /* changing the scenario has to invalidate the old results */
    sim_init(&s);
    sim_add_customer(&s, 0.0, 5.0, 1);
    sim_run(&s);
    check(s.servedCount == 1, "one served before the change");
    sim_add_customer(&s, 1.0, 5.0, 1);
    check(s.servedCount == 0, "adding a customer clears the finished run");
    check(s.customers[0].served == 0, "and marks the old customer as not served");
}

/* Stepping one event at a time has to end up exactly where running the whole
 * thing in one go does. */
static void test_step_matches_run(void) {
    static struct Simulation a, b;
    struct Event ev;
    int steps = 0;

    printf("\n[stepping matches running]\n");
    sim_init(&a);
    a.servers = 2;
    sim_generate(&a, 60, 1.5, 1.0, 4242);
    sim_run(&a);

    sim_init(&b);
    b.servers = 2;
    sim_generate(&b, 60, 1.5, 1.0, 4242);
    while (sim_step(&b, &ev)) {
        steps++;
        if (steps > 10000) break;
    }

    check(steps == 120, "60 customers mean 120 events");
    check(a.servedCount == b.servedCount, "the same number were served");
    check_close(b.totalWait, a.totalWait, 1e-9, "the same total wait");
    check_close(b.clock, a.clock, 1e-9, "the same finishing time");
    check_close(b.areaSystem, a.areaSystem, 1e-9, "the same area under the curve");
}

int main(void) {
    printf("Service Queue Simulator: self tests\n");
    printf("===================================\n");

    test_circular_queue();
    test_queue_order();
    test_stack();
    test_event_order();
    test_single_counter();
    test_two_counters();
    test_sjf_beats_fifo();
    test_priority();
    test_identities();
    test_no_time_travel();
    test_theory();
    test_simulation_matches_theory();
    test_seed_is_repeatable();
    test_save_and_load();
    test_csv_export();
    test_empty_and_edges();
    test_step_matches_run();

    printf("\n===================================\n");
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
