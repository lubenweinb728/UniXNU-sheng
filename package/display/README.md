# Internal panel scheduling on macOS 26C5035r

The board tracks the sheng versions of NativeLegacyDisplay.cpp and
NativeDpuBackend.h directly. Their starting point is GopFramebuffer 9c23b508
with the existing sheng interfaces. When updating the feed, review the changes
to both files before updating the input hashes in scripts/sheng_dpu9_frontend.py.

The boot policy enables timed presentation. The scheduler previews the same
deadline decision as dispatch without scheduling a wake or counting a latch-up.
A future frame stays in place. After a successful cursor-only submission, one
validated RGB desktop update waiting at least 8333 microseconds (one nominal
120 Hz period) can pass up to seven active cursor updates. The family retains
ownership and dispatch still checks timing, producer fences and hardware latch.
No swaps are dropped or completed early.

On a kernel built from this branch, read `sysctl kern.unixnu_dpu_counts`.
Select a policy with `sudo sysctl -w kern.unixnu_dpu_policy=5`.

| Mode | Behavior |
| --- | --- |
| 0 | Original queue order, default at boot |
| 1 | Observe promotion opportunities |
| 2 | Bounded desktop priority |
| 4 | Mode 2 plus coalescing of adjacent cursor moves |
| 5 | Mode 4 plus combining a desktop head with the next cursor move |

Mode 3 is reserved. Switch back with `sudo sysctl -w kern.unixnu_dpu_policy=0`.
An already submitted pair drains under its original contract even across a
mode change. Only validated moves of the same linear, unscaled cursor on the
existing mapping qualify. The source rectangle, size and format must match.
The scheduler excludes active middle layers. Both requests must be due.
For two moves the newer validation wins even after priority insertion.
A joint desktop update also checks the cursor producer fence. The backend
checks routing before accepting the destination. Only a confirmed latch marks
the follower covered. The family retires it at the head after its fence check.

Compare modes 1, 2, 4 and 5 using the
same pointer sweep over the Dock with the panel at 120 Hz. Take counter deltas
around each run. Compare base and cursor submissions, slow_base and slow_cursor
(over 100 ms from validation), eligible decisions and promoted requests.
Submission counts do not measure displayed FPS.

If promotions stay at zero, check ungated (outside the work loop gate),
busy (ownership or power transition), throttled (no cursor credit), link
(inconsistent links or deferred completion), mixed (non-independent requests
or conflicting fence), no_plan (no eligible validated desktop), young (below
threshold) and early (presentation time). Repeated kicks can count the same
request more than once. Check hide/show, dragging, sleep/wake and video
playback as well as continuous movement. Hardware verification is pending.


Use the deltas for pairs (candidates), mismatch (unsuitable follower),
route (routing fallback), merged (two moves confirmed together), joint
(desktop and move confirmed together), and saved (redundant presents avoided).
A zero hit count cannot establish an improvement.

The optional scripts/cursor/compare.command checks kernel-uuid.txt beside it
against kern.uuid. Supply the UUID from the built kernel. Build the helper
beside report.py with `clang -O2 -framework ApplicationServices -framework CoreFoundation dock.c -o dock`.
Automatic mode runs ten sweeps in mirrored order and restores mode 0 on exit.
The helper moves the pointer and counts movement events. It needs permission
to post and monitor events. Manual mode does not require these permissions.
