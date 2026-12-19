# Application task ownership

A process owns bounded CFlow executors. A worker pool handles computation.
A single-worker executor orders writes that share a store. Producers never
wait for capacity. Rejected jobs return a reason and run no callback.
Shutdown closes admission and drains accepted work. Destroy the pool on
its owning thread after producers have stopped. Never wait from its tasks.

## Screen work

One owner thread submits replaceable jobs to a LatestTask. One worker at
a time runs its computation. The job captures values, never a widget,
controller, native view or GPU object. The worker retains only task state.
A mutex publishes input and output. Each submission replaces the pending
input and invalidates older output. The bound per screen is one running
job, one waiting input and one result. Pocket Notes admits UTF-8 source
under 1 MiB and uses the Markdown widget's node limits.

Pause prevents starting pending work and delivering results. A running
parse can finish while paused. Resume rechecks the pending slot and the
owner drains the result before drawing. A stale revision is discarded.
Closing a screen invalidates its input and output without joining a thread.
An already started wake may finish after close, so it must only signal
an independently owned native event or a weak UI reference. No UI state is
read on a worker. Wakeups schedule a frame and carry no document.

## Background work

Executor tasks are process-local. OS scheduling owns durable reminders.
Local writes outlive screen rendering but still require OS execution time.
The owner checks the saved revision before showing success. A full queue
is a visible failure, never a synchronous fallback on the UI thread.
