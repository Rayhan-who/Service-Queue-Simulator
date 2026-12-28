# Service Queue Simulator

A queue simulator written in C. You give it a list of customers, pick how many
counters are open and how the line is ordered, and it tells you how long people
waited and how busy the counters were.

It started as a small program with one counter, where you pressed a key to serve
the next person. This version runs on an event list instead, so it can handle
several counters, different queue disciplines, and it can compare its own
answers against the standard queueing theory formulas.

## Data structures

That is really the point of the project, so here is where each one is used:

- **Circular queue** for the first come first served line. The first version
  used a plain `front` and `rear` that only ever moved forward, so after
  enough customers it said "Queue is full" even when the line was empty. This
  one wraps around and reuses the slots.
- **Two min heaps** for the other two disciplines. Shortest job first orders
  the line by service time, priority orders it by the priority number. Both are
  the same heap code with a different comparison.
- **Another min heap** for the event list, ordered by time. This is what lets
  the clock jump from one event to the next instead of being pushed along by
  hand.
- **Stack** for the service history, so the most recently served customer comes
  out first.

## Building and running

```
gcc -std=c99 -Wall -o queuesim simulation.c main.c -lm
./queuesim
```

The tests are a separate program:

```
gcc -std=c99 -Wall -o tests simulation.c test.c -lm
./tests
```

On Windows the output is `queuesim.exe`. The `-lm` is for the maths library,
which is needed for `log` and `pow`.

## The menu

```
========= Service Queue Simulator =========
 counters: 1 | discipline: First come first served | customers: 15
==========================================
  1. Add a customer
  2. Generate random customers
  3. Load a scenario from a file
  4. Save the scenario to a file
  5. Set the number of counters
  6. Set the queue discipline
  7. Step one event
  8. Run the whole simulation
  9. Show statistics
 10. Compare with queueing theory
 11. Show the customer table
 12. Show the service history
 13. Show the waiting time histogram
 14. Export the results to a CSV file
 15. Reset everything
  0. Exit
==========================================
```

Option 7 moves one event at a time, which is useful for watching what happens.
Option 8 just runs the lot.

## An example

`data/sample.txt` is a small bank branch on a busy morning, 15 customers over
27 minutes. Loading it and running it with one counter gives:

```
  ID   Arrival   Service  Prio     Start     Wait  Completion  Counter
--------------------------------------------------------------------------------
   1      0.00      4.00     3      0.00     0.00        4.00        1
   2      1.50      6.00     2      4.00     2.50       10.00        1
   3      2.00      3.00     5     10.00     8.00       13.00        1
   4      3.00      8.00     1     13.00    10.00       21.00        1
   5      5.50      2.00     4     21.00    15.50       23.00        1
   6      6.00      5.00     3     23.00    17.00       28.00        1
   7      9.00      1.50     5     28.00    19.00       29.50        1
   8     10.00      7.00     2     29.50    19.50       36.50        1
   9     12.50      3.50     3     36.50    24.00       40.00        1
  10     14.00      2.50     4     40.00    26.00       42.50        1
  11     15.00      9.00     1     42.50    27.50       51.50        1
  12     18.00      4.00     3     51.50    33.50       55.50        1
  13     21.00      1.00     5     55.50    34.50       56.50        1
  14     24.00      6.50     2     56.50    32.50       63.00        1
  15     27.00      3.00     4     63.00    36.00       66.00        1
```

Average wait 20.37 minutes, the queue reached 9 people, and the counter was
busy 100% of the time. The last customer arrived at minute 27 and did not get
out until minute 66.

## What the numbers say

The same 15 customers, run six ways:

| Counters | Discipline | Average wait | Longest wait | Average queue | Utilisation |
|---|---|---|---|---|---|
| 1 | First come first served | 20.37 | 36.00 | 4.63 | 100.0% |
| 1 | Shortest job first | 12.37 | 46.00 | 2.81 | 100.0% |
| 1 | Priority | 27.73 | 58.50 | 6.30 | 100.0% |
| 2 | First come first served | 3.60 | 7.00 | 1.59 | 97.1% |
| 2 | Shortest job first | 2.97 | 9.50 | 1.31 | 97.1% |
| 2 | Priority | 6.07 | 25.00 | 2.68 | 97.1% |

Two things come out of this:

1. **Opening a second counter does far more than changing the discipline.**
   The average wait drops from 20 minutes to under 4. No ordering trick on one
   counter gets anywhere near that, because with one counter the work simply
   does not fit in the time available.
2. **Shortest job first lowers the average but raises the worst case.** It
   takes the average from 20.37 down to 12.37, and at the same time pushes the
   longest wait from 36 up to 46. Small jobs keep jumping the queue, so the big
   job at the back keeps getting pushed back. That is the starvation problem,
   and you can see it happen here.

## Checking against queueing theory

If you generate customers with option 2, the arrival gaps and the service times
come from exponential distributions, which is what an M/M/c queue assumes. Then
option 10 puts the simulated numbers next to the formulas:

- traffic intensity, rho = lambda / (c \* mu)
- Erlang C, the chance that someone arriving finds every counter busy
- Lq, the average number waiting
- Wq, the average waiting time

With a long enough run the two columns agree. In a 2000 customer run at
lambda = 0.6 and mu = 1.0 the simulated average wait comes out around 1.64
against the theoretical 1.50, so about 9% out, and it tightens as the run gets
longer. With a short run they can be far apart, which is worth seeing for
yourself.

If rho is 1 or more the formulas have no answer, because the queue never
settles down. The program says so instead of printing nonsense.

## File formats

A scenario is a text file, one customer per line, and lines starting with `#`
are ignored:

```
# arrival service priority
0.0    4.0   3
1.5    6.0   2
```

The CSV export has one row per served customer:

```
id,arrival,service,priority,start,wait,completion,counter
1,0.0000,4.0000,3,0.0000,0.0000,4.0000,1
```

## Tests

`test.c` runs about 100 checks. The small scenarios were worked out on paper
first and the test compares against those exact numbers. It also checks a few
things that have to be true for any scenario at all:

- **Little's law.** The average number in the system has to equal the arrival
  rate times the average time in the system. In the simulation this is an
  identity rather than an approximation, so it holds to about 15 decimal
  places, and it breaks immediately if the area under the queue length curve is
  accumulated at the wrong moment.
- Nobody starts being served before they arrive, and nobody finishes before
  they start.
- Idle time plus busy time equals the number of counters times the elapsed
  time.
- Stepping one event at a time ends up in exactly the same state as running the
  whole thing at once.

The random number generator is written out in `simulation.c` rather than using
`rand()`, because `rand()` gives different numbers on different compilers and
then none of the saved results could be checked. The same seed gives the same
customers anywhere.

## What changed from the first version

- One counter became up to ten.
- Serving by hand became an event list, so arrivals and departures happen in
  the right order. The old idle time counter could never actually fire, because
  a customer's arrival time was set to the clock at the moment they were added,
  so the clock was never behind them.
- First come first served became three disciplines.
- The queue is circular now, so it stops claiming to be full.
- `scanf("%d", &choice)` became line based input. Typing a letter into the old
  menu left the character in the buffer and spun the menu forever.
- Service times are checked. The old one accepted 0 and negative numbers.
- Added time weighted statistics (average queue length, average number in the
  system, per counter utilisation) instead of only per customer averages.
- Added the queueing theory comparison, the histogram, saving and loading
  scenarios, CSV export, and the tests.
