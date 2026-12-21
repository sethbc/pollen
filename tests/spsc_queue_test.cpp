// Host unit tests for pollen::SpscQueue. Run with `make test`.
#include "../src/spsc_queue.h"
#include "check.h"

int main()
{
    pollen::SpscQueue<int, 4> q; // holds 3
    int                       v = 0;
    CHECK(q.Empty());
    CHECK(!q.Pop(&v));
    CHECK(q.Push(1));
    CHECK(q.Push(2));
    CHECK(q.Push(3));
    CHECK(!q.Push(4)); // full
    CHECK(q.Pop(&v) && v == 1);
    CHECK(q.Push(5)); // wraps around
    CHECK(q.Pop(&v) && v == 2);
    CHECK(q.Pop(&v) && v == 3);
    CHECK(q.Pop(&v) && v == 5);
    CHECK(q.Empty());
    return Report("SPSC queue");
}
