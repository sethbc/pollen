// Host unit tests for pollen::PotTakeover. Run with `make test`.
#include "../src/pot_takeover.h"
#include "check.h"

using pollen::PotTakeover;

int main()
{
    PotTakeover t;
    t.Reset(0.5f);
    CHECK(!t.Process(0.5f));
    CHECK(!t.Process(0.52f)); // jitter below the threshold is ignored
    CHECK(!t.Process(0.48f));
    CHECK(t.Process(0.6f)); // a real turn takes over
    CHECK(t.Process(0.5f)); // and stays live
    t.Reset(0.2f);
    CHECK(!t.Live());
    CHECK(t.Process(0.1f));
    return Report("pot takeover");
}
