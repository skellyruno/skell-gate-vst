import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from windows_mmcss_diagnostic import prepare_host, validate_diagnostic


class SchedulingDiagnosticTests(unittest.TestCase):
    def test_rejects_wrong_pinned_source_without_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Host.cpp"
            path.write_bytes(b"changed source\r\n")
            with self.assertRaisesRegex(ValueError, "Unexpected pinned"):
                prepare_host(path)
            self.assertEqual(path.read_bytes(), b"changed source\r\n")

    def test_reports_must_prove_requested_mode_and_cycle_coverage(self):
        report = dict(diagnostic_mmcss_requested=True, diagnostic_mmcss_applied=True,
                      worker_cycle_samples=45000, planned_blocks=45000, worker_cycles_p99=120000,
                      deadline_miss_details=[])
        with patch("windows_mmcss_diagnostic.validate_report") as gate:
            validate_diagnostic(report, 192000, 256, True, True)
            gate.assert_called_once_with(report, 192000, 256, True)
            for field, value in (("diagnostic_mmcss_requested", False), ("diagnostic_mmcss_applied", False),
                                 ("worker_cycle_samples", 44999), ("worker_cycles_p99", None),
                                 ("deadline_miss_details", [{"worker_cpu_cycles": None}])):
                with self.subTest(field=field), self.assertRaises(ValueError):
                    validate_diagnostic(dict(report, **{field: value}), 192000, 256, True, True)
            self.assertEqual(gate.call_count, 1)

    def test_diagnostic_never_overrides_strict_gate_failure(self):
        report = dict(diagnostic_mmcss_requested=True, diagnostic_mmcss_applied=True,
                      worker_cycle_samples=45000, planned_blocks=45000, worker_cycles_p99=120000,
                      deadline_miss_details=[{"worker_cpu_cycles": 400000}])
        with patch("windows_mmcss_diagnostic.validate_report", side_effect=ValueError("deadline miss")):
            with self.assertRaisesRegex(ValueError, "deadline miss"):
                validate_diagnostic(report, 192000, 256, True, True)


if __name__ == "__main__":
    unittest.main()
