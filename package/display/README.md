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
Use `sudo sysctl -w kern.unixnu_dpu_policy=0` for stock order, 1 for observation
or 2 for active scheduling (default at boot). Compare modes 1 and 2 using the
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
