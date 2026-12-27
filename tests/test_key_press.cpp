#include "test_framework.h"

#include "core/key_press.h"

TEST_CASE(KeyPress_FiresOncePerPress)
{
    KeyPress k;
    CHECK(!k.Update(false, false, false));
    CHECK(k.Update(true, true, false));
    CHECK(!k.Update(true, true, false));   // held: auto-repeat keeps setting "tapped"
    CHECK(!k.Update(true, false, false));
    CHECK(!k.Update(false, true, false));  // released
    CHECK(k.Update(true, true, false));    // pressed again
}

TEST_CASE(KeyPress_SeesTapsBetweenPolls)
{
    KeyPress k;
    k.Update(false, false, false);
    CHECK(k.Update(false, true, false));
    CHECK(!k.Update(false, false, false));
}

TEST_CASE(KeyPress_IgnoresPressFromBeforeTheFirstPoll)
{
    KeyPress k;
    CHECK(!k.Update(false, true, false));
    CHECK(k.Update(true, true, false));
}

TEST_CASE(KeyPress_BindingTheKeyDoesNotTriggerIt)
{
    KeyPress k;
    k.Update(false, false, false);
    CHECK(!k.Update(true, true, true));    // pressed while the hotkey is being chosen
    CHECK(!k.Update(true, true, false));   // still held after it was bound
    CHECK(!k.Update(false, true, false));
    CHECK(k.Update(true, true, false));    // the next press counts
}
