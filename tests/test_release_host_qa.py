import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from run_windows_host_qa import validate_report


class PacedHostGateTests(unittest.TestCase):
    def setUp(self):
        self.report = dict(plugin="SkellGlitch", version="1.7.3", sample_rate=192000,
                           block_size=256, instances=2, planned_blocks=45000, blocks=45000,
                           requested_cycles=40, editor_opens=40, editor_closes=40,
                           deadline_misses=0, nonfinite_samples=0, samples_above_full_scale=0,
                           state_parameter_failures=0, fixture_parameters=4, fixture_writes=8,
                           reported_latency_samples=47, passed=True, state_parameters_expected=100,
                           state_parameters_checked=100, lifecycle=[{"closed_during_playback": True} for _ in range(40)],
                           rms=.1, max_us=1000, deadline_miss_details=[])

    def test_complete_report(self):
        validate_report(self.report, 192000, 256, True)
        self.report["reported_latency_samples"] = 0
        validate_report(self.report, 192000, 256, False)

    def test_failed_or_incomplete_report(self):
        for field, value in (("blocks", 44999), ("editor_closes", 39), ("state_parameters_checked", 0),
                             ("reported_latency_samples", 0), ("max_us", 1400), ("rms", float("nan")),
                             ("deadline_misses", 1), ("passed", False), ("deadline_miss_details", [{}]),
                             ("fixture_writes", 7), ("nonfinite_samples", 1)):
            with self.subTest(field=field):
                bad = copy.deepcopy(self.report)
                bad[field] = value
                with self.assertRaises(ValueError):
                    validate_report(bad, 192000, 256, True)

    def test_editor_must_close_during_playback(self):
        self.report["lifecycle"][-1]["closed_during_playback"] = False
        with self.assertRaises(ValueError):
            validate_report(self.report, 192000, 256, True)


if __name__ == "__main__":
    unittest.main()
