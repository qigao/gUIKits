#include "views/hover_trigger.h"

#include <tinytest.hpp>
#undef info // HoverTrigger exposes an info() accessor.


namespace {

struct Clock
{
	double now = 0.0;
	double operator()() const { return now; }
};

} // namespace

spec("Hover trigger")
{
	it("HoverTrigger shows after the mouse rests, hides on any movement")
	{
		Clock clock;
		HoverTrigger trigger([&clock] { return clock.now; });
		trigger.setDelayForTest(0.3);

		HoverTrigger::Target word{HoverTrigger::Zone::Text, 4, 10};

		// A move arms; the delay elapses on stationary frames after the move.
		trigger.update(true, false, word);
		clock.now += 0.1;
		trigger.update(false, false, word);
		check_false(trigger.info().active);
		clock.now += 0.3;
		trigger.update(false, false, word);
		check(trigger.info().active);
		check_equal(trigger.info().row, 4);
		check_equal(trigger.info().column, 10);

		// ANY movement hides immediately — even staying on the same target.
		trigger.update(true, false, word);
		check_false(trigger.info().active);

		// Resting again re-shows after a fresh delay (re-armed by the move).
		clock.now += 0.1;
		trigger.update(false, false, word);
		check_false(trigger.info().active);
		clock.now += 0.3;
		trigger.update(false, false, word);
		check(trigger.info().active);
	}

	group("HoverTrigger dismissal")
	{
		const auto expectDismissed = [](bool moved, bool dismissed, HoverTrigger::Target next) {
			Clock clock;
			HoverTrigger trigger([&clock] { return clock.now; });
			trigger.setDelayForTest(0.05);

			const HoverTrigger::Target word{HoverTrigger::Zone::Text, 0, 5};
			trigger.update(true, false, word);
			clock.now += 0.1;
			trigger.update(false, false, word);
			check(trigger.info().active);

			trigger.update(moved, dismissed, next);
			check_false(trigger.info().active);
		};

		it("hides immediately when dismissed while resting")
		{
			expectDismissed(false, true, {HoverTrigger::Zone::Text, 0, 5});
		}

		it("hides immediately when dismissed with movement")
		{
			expectDismissed(true, true, {HoverTrigger::Zone::Text, 0, 5});
		}

		it("hides immediately when leaving every zone")
		{
			expectDismissed(false, false, {});
		}
	}

	it("HoverTrigger stays hidden after keydown until the mouse moves (VSCode rule)")
	{
		Clock clock;
		HoverTrigger trigger([&clock] { return clock.now; });
		trigger.setDelayForTest(0.05);

		HoverTrigger::Target word{HoverTrigger::Zone::Text, 0, 5};

		// Arm via movement, let it fire.
		trigger.update(true, false, word);
		clock.now += 0.1;
		trigger.update(false, false, word);
		check(trigger.info().active);

		// Arrow key: hide.
		trigger.update(false, true, word);
		check_false(trigger.info().active);

		// Parked mouse must NOT bring it back, no matter how long we wait.
		clock.now += 10.0;
		trigger.update(false, false, word);
		check_false(trigger.info().active);
		clock.now += 10.0;
		trigger.update(false, false, word);
		check_false(trigger.info().active);

		// Only an actual mouse move re-arms.
		trigger.update(true, false, word);
		check_false(trigger.info().active);
		clock.now += 0.1;
		trigger.update(false, false, word);
		check(trigger.info().active);
	}

	it("HoverTrigger never fires while the mouse keeps moving")
	{
		Clock clock;
		HoverTrigger trigger([&clock] { return clock.now; });
		trigger.setDelayForTest(0.05);

		HoverTrigger::Target word{HoverTrigger::Zone::Text, 1, 3};
		for (int i = 0; i < 10; ++i)
		{
			trigger.update(true, false, word);
			clock.now += 0.1;
		}
		check_false(trigger.info().active);
	}
}
