/* main.c
 * The menu for the service queue simulator.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "simulation.h"

static struct Simulation sim;

/* ---------------- reading input ---------------- */
/* Everything goes through fgets. The old version used scanf("%d"), and typing
   a letter there left the bad character in the buffer and spun the menu
   forever. */

static void read_line(char *buffer, int size) {
    if (fgets(buffer, size, stdin) == NULL) {
        printf("\nNo more input. Bye.\n");
        exit(0);
    }
    if (strchr(buffer, '\n') == NULL) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF);
    }
    buffer[strcspn(buffer, "\r\n")] = '\0';
}

static int read_int(const char *msg, int min, int max) {
    char line[100], extra;
    int x;
    while (1) {
        printf("%s", msg);
        read_line(line, sizeof(line));
        if (sscanf(line, "%d %c", &x, &extra) == 1 && x >= min && x <= max) return x;
        printf("Invalid input! Enter a whole number from %d to %d.\n", min, max);
    }
}

static double read_double(const char *msg, double min, double max) {
    char line[100], extra;
    double x;
    while (1) {
        printf("%s", msg);
        read_line(line, sizeof(line));
        if (sscanf(line, "%lf %c", &x, &extra) == 1 && x >= min && x <= max) return x;
        printf("Invalid input! Enter a number from %.2f to %.2f.\n", min, max);
    }
}

static void read_text(const char *msg, char *out, int size) {
    while (1) {
        printf("%s", msg);
        read_line(out, size);
        if (out[0] != '\0') return;
        printf("That can not be empty.\n");
    }
}

/* ---------------- printing ---------------- */

static const char *discipline_name(int d) {
    if (d == SJF) return "Shortest job first";
    if (d == PRIORITY) return "Priority";
    return "First come first served";
}

static void print_customer_row(const struct Customer *c) {
    printf("%4d %9.2f %9.2f %5d", c->id, c->arrivalTime, c->serviceTime, c->priority);
    if (c->server >= 0) {
        printf(" %9.2f %8.2f %11.2f %8d\n", c->startTime, c->waitTime,
               c->completionTime, c->server + 1);
    } else {
        printf(" %9s %8s %11s %8s\n", "-", "-", "-", "-");
    }
}

static void print_table_header(void) {
    printf("%4s %9s %9s %5s %9s %8s %11s %8s\n",
           "ID", "Arrival", "Service", "Prio", "Start", "Wait", "Completion", "Counter");
    printf("--------------------------------------------------------------------------------\n");
}

static void show_customers(void) {
    int i;
    printf("\n--- Customers ---\n");
    if (sim.customerCount == 0) {
        printf("No customers yet.\n");
        return;
    }
    print_table_header();
    for (i = 0; i < sim.customerCount; i++) {
        print_customer_row(&sim.customers[i]);
    }
    printf("\nTotal customers: %d, served: %d, still waiting: %d\n",
           sim.customerCount, sim.servedCount, queue_size(&sim.line));
}

static void show_history(void) {
    int i;
    printf("\n--- Service History (last served first) ---\n");
    if (stack_empty(&sim.history)) {
        printf("Nobody has been served yet.\n");
        return;
    }
    print_table_header();
    for (i = sim.history.top; i >= 0; i--) {
        print_customer_row(&sim.customers[sim.history.items[i]]);
    }
}

static void show_statistics(void) {
    int i;
    printf("\n--- Simulation Statistics ---\n");
    if (sim.servedCount == 0) {
        printf("Nothing has been served yet. Run the simulation first.\n");
        return;
    }

    printf("Counters open            : %d\n", sim.servers);
    printf("Discipline               : %s\n", discipline_name(sim.line.discipline));
    printf("Customers served         : %d of %d\n", sim.servedCount, sim.customerCount);
    printf("Clock started at         : %.2f\n", sim.startClock);
    printf("Clock now                : %.2f\n", sim.clock);
    printf("\n");
    printf("Average waiting time     : %.4f\n", sim_avg_wait(&sim));
    printf("Average service time     : %.4f\n", sim_avg_service(&sim));
    printf("Average time in system   : %.4f\n", sim_avg_system_time(&sim));
    printf("Longest wait             : %.4f\n", sim.maxWait);
    printf("Longest service          : %.4f\n", sim.maxService);
    printf("\n");
    printf("Average queue length     : %.4f\n", sim_avg_queue_length(&sim));
    printf("Average number in system : %.4f\n", sim_avg_in_system(&sim));
    printf("Longest queue seen       : %d\n", sim.maxQueueLength);
    printf("Counter utilisation      : %.2f%%\n", 100.0 * sim_utilisation(&sim));
    printf("Total idle time          : %.4f (over %d counter(s))\n",
           sim_total_idle(&sim), sim.servers);
    printf("Throughput               : %.4f customers per unit time\n", sim_throughput(&sim));

    printf("\nPer counter:\n");
    for (i = 0; i < sim.servers; i++) {
        double t = sim.clock - sim.startClock;
        double busy = sim.serverBusyTime[i];
        printf("  counter %d: busy %.2f", i + 1, busy);
        if (t > 0.0) printf(" (%.1f%%)", 100.0 * busy / t);
        printf("\n");
    }

    /* Little's law says the average number in the system equals the arrival
       rate times the average time in the system. It should come out exact. */
    double left = sim_avg_in_system(&sim);
    double right = sim_throughput(&sim) * sim_avg_system_time(&sim);
    printf("\nLittle's law check: L = %.6f, lambda x W = %.6f, difference %.2e\n",
           left, right, left - right);
}

static void compare_with_theory(void) {
    printf("\n--- Simulation against M/M/c theory ---\n");
    if (!sim.generated) {
        printf("This only works for randomly generated customers, because the\n");
        printf("formulas need the arrival rate and the service rate.\n");
        return;
    }
    if (sim.servedCount == 0) {
        printf("Run the simulation first.\n");
        return;
    }
    if (sim.line.discipline != FIFO) {
        printf("Note: the formulas assume first come first served, and this run\n");
        printf("used %s. The averages still match, the waiting times will not.\n",
               discipline_name(sim.line.discipline));
    }

    double lambda = sim.genLambda;
    double mu = sim.genMu;
    double rho = lambda / (sim.servers * mu);

    printf("\nArrival rate lambda      : %.4f\n", lambda);
    printf("Service rate mu          : %.4f\n", mu);
    printf("Counters c               : %d\n", sim.servers);
    printf("Traffic intensity rho    : %.4f\n", rho);

    if (rho >= 1.0) {
        printf("\nrho is 1 or more, so the queue is unstable and the formulas do\n");
        printf("not apply. The line just keeps growing.\n");
        return;
    }

    double pWait = theory_erlang_c(sim.servers, lambda, mu);
    double lq = theory_lq(sim.servers, lambda, mu);
    double wq = theory_wq(sim.servers, lambda, mu);

    printf("Chance of having to wait : %.4f\n", pWait);
    printf("\n%-26s %12s %12s\n", "", "simulated", "theory");
    printf("---------------------------------------------------\n");
    printf("%-26s %12.4f %12.4f\n", "average wait Wq", sim_avg_wait(&sim), wq);
    printf("%-26s %12.4f %12.4f\n", "average queue length Lq", sim_avg_queue_length(&sim), lq);
    printf("%-26s %12.4f %12.4f\n", "utilisation", sim_utilisation(&sim), rho);
    printf("\nThe two columns move together as the number of customers goes up.\n");
    printf("With a short run they can be quite far apart.\n");
}

static void show_histogram(void) {
    int buckets[10];
    int i, b, maxCount = 0;
    double width;

    printf("\n--- Waiting Time Histogram ---\n");
    if (sim.servedCount == 0) {
        printf("Run the simulation first.\n");
        return;
    }
    if (sim.maxWait <= 0.0) {
        printf("Nobody waited at all.\n");
        return;
    }

    for (i = 0; i < 10; i++) buckets[i] = 0;
    width = sim.maxWait / 10.0;

    for (i = 0; i < sim.customerCount; i++) {
        if (!sim.customers[i].served) continue;
        b = (int)(sim.customers[i].waitTime / width);
        if (b > 9) b = 9;
        if (b < 0) b = 0;
        buckets[b]++;
    }
    for (i = 0; i < 10; i++) {
        if (buckets[i] > maxCount) maxCount = buckets[i];
    }

    for (i = 0; i < 10; i++) {
        int stars = maxCount > 0 ? (buckets[i] * 40) / maxCount : 0;
        int k;
        printf("%6.2f - %6.2f | ", i * width, (i + 1) * width);
        for (k = 0; k < stars; k++) printf("*");
        printf(" %d\n", buckets[i]);
    }
}

/* ---------------- menu actions ---------------- */

static void add_customer(void) {
    double arrival, service;
    int priority;

    printf("\n--- Add a customer ---\n");
    arrival = read_double("Arrival time: ", 0.0, 1000000.0);
    service = read_double("Service time: ", 0.01, 100000.0);
    priority = read_int("Priority (1 is highest, 5 is lowest): ", 1, 5);

    if (sim_add_customer(&sim, arrival, service, priority)) {
        printf("Customer %d added, arriving at %.2f.\n", sim.customerCount, arrival);
        printf("The run was cleared because the scenario changed.\n");
    } else {
        printf("The list is full, no more customers can be added.\n");
    }
}

static void generate_customers(void) {
    int n;
    double lambda, mu;
    int seed;

    printf("\n--- Generate random customers ---\n");
    printf("Arrivals and service times come from exponential distributions,\n");
    printf("which is what the M/M/c formulas assume.\n\n");

    n = read_int("How many customers: ", 1, MAX_CUSTOMERS);
    lambda = read_double("Arrival rate lambda (customers per unit time): ", 0.0001, 1000.0);
    mu = read_double("Service rate mu (customers per unit time per counter): ", 0.0001, 1000.0);
    seed = read_int("Seed (same seed gives the same customers): ", 1, 1000000000);

    sim_generate(&sim, n, lambda, mu, (unsigned long long)seed);
    printf("\nGenerated %d customers.\n", sim.customerCount);
    printf("rho = %.4f with %d counter(s). ", lambda / (sim.servers * mu), sim.servers);
    if (lambda / (sim.servers * mu) >= 1.0) {
        printf("That is 1 or more, so expect a very long queue.\n");
    } else {
        printf("\n");
    }
}

static void load_scenario(void) {
    char path[200];
    int loaded;

    printf("\n--- Load a scenario ---\n");
    read_text("File name: ", path, sizeof(path));
    loaded = sim_load_scenario(&sim, path);
    if (loaded < 0) {
        printf("Could not open %s\n", path);
    } else if (loaded == 0) {
        printf("No usable lines in %s. Each line should be: arrival service priority\n", path);
    } else {
        printf("Loaded %d customer(s) from %s\n", loaded, path);
    }
}

static void save_scenario(void) {
    char path[200];
    printf("\n--- Save the scenario ---\n");
    if (sim.customerCount == 0) {
        printf("There is nothing to save.\n");
        return;
    }
    read_text("File name: ", path, sizeof(path));
    if (sim_save_scenario(&sim, path)) {
        printf("Saved %d customer(s) to %s\n", sim.customerCount, path);
    } else {
        printf("Could not write to %s\n", path);
    }
}

static void export_csv(void) {
    char path[200];
    printf("\n--- Export the results ---\n");
    if (sim.servedCount == 0) {
        printf("Run the simulation first, there are no results yet.\n");
        return;
    }
    read_text("File name: ", path, sizeof(path));
    if (sim_export_csv(&sim, path)) {
        printf("Wrote %d served customer(s) to %s\n", sim.servedCount, path);
    } else {
        printf("Could not write to %s\n", path);
    }
}

static void step_once(void) {
    struct Event ev;

    if (sim.customerCount == 0) {
        printf("\nThere are no customers. Add some or generate some first.\n");
        return;
    }
    if (sim.finished && !sim.running) {
        printf("\nThe run is already finished. Reset or change the scenario to go again.\n");
        return;
    }
    if (!sim_step(&sim, &ev)) {
        printf("\nThe event list is empty, the run is over.\n");
        return;
    }

    printf("\n[time %.2f] ", ev.time);
    if (ev.type == EVENT_ARRIVAL) {
        struct Customer *c = &sim.customers[ev.customer];
        printf("customer %d arrives (service %.2f, priority %d)\n", c->id, c->serviceTime, c->priority);
        if (c->served || c->server >= 0) {
            printf("          goes straight to counter %d\n", c->server + 1);
        } else {
            printf("          joins the line, %d waiting\n", queue_size(&sim.line));
        }
    } else {
        struct Customer *c = &sim.customers[ev.customer];
        printf("customer %d leaves counter %d (waited %.2f)\n", c->id, ev.server + 1, c->waitTime);
        printf("          %d still waiting, %d counter(s) busy\n", queue_size(&sim.line), sim.busyServers);
    }
}

static void run_all(void) {
    if (sim.customerCount == 0) {
        printf("\nThere are no customers. Add some or generate some first.\n");
        return;
    }
    sim_run(&sim);
    printf("\nRan the whole simulation. %d customer(s) served, clock is at %.2f.\n",
           sim.servedCount, sim.clock);
    printf("Pick option 9 to see the statistics.\n");
}

static void set_servers(void) {
    printf("\n--- Number of counters ---\n");
    sim.servers = read_int("How many counters are open: ", 1, MAX_SERVERS);
    sim_clear_run(&sim);
    printf("Set to %d counter(s). The run was cleared.\n", sim.servers);
}

static void set_discipline(void) {
    int choice;
    printf("\n--- Queue discipline ---\n");
    printf("1. First come first served (a circular queue)\n");
    printf("2. Shortest job first (a min heap on service time)\n");
    printf("3. Priority (a min heap on the priority number)\n");
    choice = read_int("Choice: ", 1, 3);

    if (choice == 1) queue_init(&sim.line, FIFO);
    else if (choice == 2) queue_init(&sim.line, SJF);
    else queue_init(&sim.line, PRIORITY);

    sim_clear_run(&sim);
    printf("Set to %s. The run was cleared.\n", discipline_name(sim.line.discipline));
}

static void menu(void) {
    printf("\n\n========= Service Queue Simulator =========\n");
    printf(" counters: %d | discipline: %s | customers: %d\n",
           sim.servers, discipline_name(sim.line.discipline), sim.customerCount);
    printf("==========================================\n");
    printf("  1. Add a customer\n");
    printf("  2. Generate random customers\n");
    printf("  3. Load a scenario from a file\n");
    printf("  4. Save the scenario to a file\n");
    printf("  5. Set the number of counters\n");
    printf("  6. Set the queue discipline\n");
    printf("  7. Step one event\n");
    printf("  8. Run the whole simulation\n");
    printf("  9. Show statistics\n");
    printf(" 10. Compare with queueing theory\n");
    printf(" 11. Show the customer table\n");
    printf(" 12. Show the service history\n");
    printf(" 13. Show the waiting time histogram\n");
    printf(" 14. Export the results to a CSV file\n");
    printf(" 15. Reset everything\n");
    printf("  0. Exit\n");
    printf("==========================================\n");
}

int main(void) {
    sim_init(&sim);

    while (1) {
        menu();
        int choice = read_int("Enter choice: ", 0, 15);

        switch (choice) {
            case 1: add_customer(); break;
            case 2: generate_customers(); break;
            case 3: load_scenario(); break;
            case 4: save_scenario(); break;
            case 5: set_servers(); break;
            case 6: set_discipline(); break;
            case 7: step_once(); break;
            case 8: run_all(); break;
            case 9: show_statistics(); break;
            case 10: compare_with_theory(); break;
            case 11: show_customers(); break;
            case 12: show_history(); break;
            case 13: show_histogram(); break;
            case 14: export_csv(); break;
            case 15:
                sim_reset(&sim);
                printf("\nEverything cleared. %d counter(s), %s.\n",
                       sim.servers, discipline_name(sim.line.discipline));
                break;
            case 0:
                printf("\nClosing the simulator. Goodbye.\n");
                return 0;
        }
    }
}
