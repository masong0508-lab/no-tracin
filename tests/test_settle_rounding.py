"""Characterize the current soft-body settling asymmetry and test a candidate.

No private assets or cartridge modification. The original C function is
extracted from the production file and compiled twice: unchanged, and with
only the partial-settle correction changed. This is an explicit known-bug
witness, not an acceptance test for biased gameplay. Replace this diagnostic
with strict production regressions when a complete private build validates
the eventual fix.
"""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
OLD_STEP = "v + ((want[k] - v) >> 2)"
NEW_STEP = "v + balanced_step(want[k] - v)"

PREAMBLE = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int32_t s32;
#define NF 16
#define NB 18
typedef struct { s32 x, y, z, px, py, pz; } Node;
static Node nd[NB];
static s32 cen[3], ax_r[3], ax_u[3], ax_f[3];
static s32 prev_r[3], prev_u[3], prev_f[3];
static s32 wing_off;

/* Proposed partial-damping adjustment only. C division truncates toward
   zero; a nonzero residual always moves at least one quantum toward zero. */
static s32 balanced_step(s32 delta)
{
    s32 step = delta / 4;
    return step ? step : (delta > 0) - (delta < 0);
}
"""

HARNESS = r"""
static void canonical_axes(void)
{
    memset(cen, 0, sizeof cen);
    memset(ax_r, 0, sizeof ax_r);
    memset(ax_u, 0, sizeof ax_u);
    memset(ax_f, 0, sizeof ax_f);
    ax_r[0] = ax_u[1] = ax_f[2] = 16384;
    memcpy(prev_r, ax_r, sizeof prev_r);
    memcpy(prev_u, ax_u, sizeof prev_u);
    memcpy(prev_f, ax_f, sizeof prev_f);
    wing_off = 0;
}

/* All sixteen equal-mass frame nodes have equal and opposite velocities,
   so the mean velocity is exactly zero. No rotation, road or collision
   terms enter the isolated partial settling calculation. */
static void paired_motion(s32 speed)
{
    canonical_axes();
    memset(nd, 0, sizeof nd);
    for (int i = 0; i < NF; ++i) {
        nd[i].x = (i & 1) ? -1024 : 1024;
        nd[i].z = (i / 2 - 3) * 256;
        nd[i].px = nd[i].x - ((i & 1) ? -speed : speed);
        nd[i].pz = nd[i].z;
    }
}
static s32 vx(int i) { return nd[i].x - nd[i].px; }

static void check_pairs(s32 positive, s32 negative)
{
    for (int i = 0; i < NF; i += 2) {
        assert(vx(i) == positive && vx(i + 1) == negative);
        assert(nd[i].y == nd[i].py && nd[i + 1].y == nd[i + 1].py);
        assert(nd[i].z == nd[i].pz && nd[i + 1].z == nd[i + 1].pz);
    }
}

/* Small synthetic Q14 yaw increments, at a fixed 16-world-unit lever arm.
   The fixture intentionally holds the moment arms fixed to isolate how
   the full-settle arithmetic treats opposite angular inputs. */
static s32 yaw_velocity(s32 sine)
{
    canonical_axes();
    memset(nd, 0, sizeof nd);
    for (int i = 0; i < NF; ++i) {
        nd[i].z = nd[i].pz = (i & 1) ? -4096 : 4096;
    }
    ax_r[2] = -sine;
    ax_f[0] = sine;
    settle(1);
    return vx(0);
}

int main(void)
{
    int biased = 0, candidate_biased = 0, max_ticks = 0;
    for (s32 speed = 1; speed <= 6000; ++speed) {
        paired_motion(speed);
        settle(0);
        /* Independent integer formula for the current signed floor shift. */
        s32 pos = speed - (speed + 3) / 4;
        s32 neg = -speed + speed / 4;
        check_pairs(pos, neg);
        if (pos + neg) ++biased;

        paired_motion(speed);
        s32 last = speed;
        int ticks;
        for (ticks = 0; ticks < 64; ++ticks) {
            settle_candidate(0);
            s32 p = vx(0), n = vx(1);
            if (p + n) ++candidate_biased;
            check_pairs(p, n);
            assert(p >= 0 && n <= 0);
            assert(p <= last && (last == 0 || p < last));
            last = p;
            if (!p && !n) break;
        }
        assert(ticks < 64);
        if (ticks + 1 > max_ticks) max_ticks = ticks + 1;
    }
    int angular_biased = 0;
    for (s32 sine = 1; sine <= 128; ++sine) {
        s32 pos = yaw_velocity(sine);
        s32 neg = yaw_velocity(-sine);
        /* Independently evaluate both stages of the current floor rounding. */
        assert(pos == ((sine / 2) * 2) / 4);
        assert(neg == -((((sine + 1) / 2) * 2) + 3) / 4);
        if (pos + neg) ++angular_biased;
    }
    printf("Partial-settle witness: %d/6000 biased; candidate: %d; max ticks: %d\\n",
           biased, candidate_biased, max_ticks);
    printf("Full-settle yaw witness: %d/128 biased\\n", angular_biased);
    /* Characterize the known old behavior; the future production fix must
       replace these two legacy expectations with strict symmetry tests. */
    assert(biased == 4500 && angular_biased == 96);
    assert(candidate_biased == 0 && max_ticks == 31);
    return 0;
}
"""


class SettleRoundingDiagnostic(unittest.TestCase):
    def test_current_solver_and_partial_damping_candidate(self):
        compiler = shlex.split(os.environ.get("HOST_CC", "cc"))
        if not compiler or not shutil.which(compiler[0]):
            self.skipTest("Host C compiler unavailable")
        source = (ROOT / "src" / "softbody.c").read_text()
        start = source.index("static void settle(s32 full)")
        end = source.index("\n}\n", start) + 2
        settle = source[start:end]
        self.assertEqual(settle.count(OLD_STEP), 1,
                         "Revisit this known-bug witness after changing settle()")
        candidate = settle.replace("static void settle(", "static void settle_candidate(", 1)
        candidate = candidate.replace(OLD_STEP, NEW_STEP, 1)
        with tempfile.TemporaryDirectory(prefix="notracin-settle-rounding-") as tmp:
            work = Path(tmp)
            c = work / "settle_rounding.c"
            exe = work / "settle_rounding"
            c.write_text(PREAMBLE + "\n" + settle + "\n" + candidate + "\n" + HARNESS)
            subprocess.run([*compiler, "-std=c99", "-O2", str(c), "-o", str(exe)],
                           check=True, timeout=30)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=15)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            print(run.stdout, end="")


if __name__ == "__main__":
    unittest.main()
