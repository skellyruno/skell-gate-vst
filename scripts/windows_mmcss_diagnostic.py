#!/usr/bin/env python3
"""Independent diagnostic only: compare default and MMCSS audio worker scheduling.

Never replaces the strict packaged-binary timing gate or changes plugin source.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

from run_windows_host_qa import CASES, CYCLES, INSTANCES, SECONDS, extract_verified, fixture, validate_report

PINNED_HOST_SHA = "0fc2fd6b681318d495c792f1e6e24434dd1608967033d5e03fe0c8db235e4447"


def prepare_host(path):
    # Git Windows checkout may convert LF to CRLF; verify canonical bytes.
    original = path.read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(original).hexdigest() != PINNED_HOST_SHA:
        raise ValueError("Unexpected pinned Quick4 host source")
    source = original.decode("utf-8")

    def replace(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError("Diagnostic patch anchor changed")
        source = source.replace(old, new)

    replace("using namespace juce;", r'''#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <avrt.h>
#pragma comment(lib, "avrt.lib")
#else
#error This diagnostic is only for the Windows test host
#endif
#include <cstdlib>
// The opt-in scheduler applies only to the test host's audio worker.
// Registration failures are reported, never counted as MMCSS evidence.
struct DiagnosticScheduling {
    HANDLE handle = nullptr;
    bool applied = false;
    explicit DiagnosticScheduling(bool requested) {
        if (requested) {
            DWORD index = 0;
            handle = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
            if (handle) applied = AvSetMmThreadPriority(handle, AVRT_PRIORITY_HIGH) != FALSE;
        }
    }
    ~DiagnosticScheduling() { if (handle) AvRevertMmThreadCharacteristics(handle); }
};
static int64_t diagnosticCycles() {
    ULONG64 cycles = 0;
    return QueryThreadCycleTime(GetCurrentThread(), &cycles) ? static_cast<int64_t>(cycles) : -1;
}
using namespace juce;''')
    replace("double process(int block,int rate,double* cpu=nullptr)",
            "double process(int block,int rate,double* cpu=nullptr,int64_t* cycles=nullptr)")
    replace("const auto cpuStart=cpu?threadCpuUs():-1.;auto start=Clock::now();",
            "const auto cpuStart=cpu?threadCpuUs():-1.;const auto cycleStart=cycles?diagnosticCycles():-1;auto start=Clock::now();")
    replace("if(cpu){const auto end=threadCpuUs();",
            "if(cycles){const auto end=diagnosticCycles();*cycles=cycleStart>=0&&end>=cycleStart?end-cycleStart:-1;}if(cpu){const auto end=threadCpuUs();")
    replace("double wallUs,cpuUs,largestInstanceUs;};", "double wallUs,cpuUs,largestInstanceUs;int64_t cycles;};")
    replace("std::thread worker([&]{try{auto next=Clock::now();",
            '''const auto* mode=std::getenv("SKELL_DIAGNOSTIC_MMCSS");
        const bool mmcssRequested=mode && std::string(mode)=="1";
        bool mmcssApplied=false;
        std::vector<int64_t> callbackCycles;callbackCycles.reserve(size_t(planned));
        std::thread worker([&]{try{DiagnosticScheduling scheduling(mmcssRequested);mmcssApplied=scheduling.applied;auto next=Clock::now();''')
    replace("bool cpuValid=true;for(auto& s:sessions){double cpu=-1;const auto wall=s->process(block,rate,&cpu);",
            "bool cpuValid=true;int64_t cyclesTotal=0;bool cyclesValid=true;for(auto& s:sessions){double cpu=-1;int64_t cycles=-1;const auto wall=s->process(block,rate,&cpu,&cycles);if(cycles<0)cyclesValid=false;else cyclesTotal+=cycles;")
    replace("timings.push_back(elapsed);if(elapsed>budget)",
            "timings.push_back(elapsed);if(cyclesValid)callbackCycles.push_back(cyclesTotal);if(elapsed>budget)")
    replace("elapsed,cpuValid?cpuTotal:-1.,largest});", "elapsed,cpuValid?cpuTotal:-1.,largest,cyclesValid?cyclesTotal:-1});")
    replace('put(*item,"largest_instance_wall_us",m.largestInstanceUs);',
            'put(*item,"largest_instance_wall_us",m.largestInstanceUs);put(*item,"worker_cpu_cycles",m.cycles>=0?var(static_cast<juce::int64>(m.cycles)):var());')
    replace('put(*report,"thread_cpu_clock_available",threadCpuUs()>=0);', '''put(*report,"thread_cpu_clock_available",threadCpuUs()>=0);
        std::sort(callbackCycles.begin(),callbackCycles.end());
        put(*report,"diagnostic_mmcss_requested",mmcssRequested);put(*report,"diagnostic_mmcss_applied",mmcssApplied);
        put(*report,"worker_cycle_samples",static_cast<int>(callbackCycles.size()));
        put(*report,"worker_cycles_p99",callbackCycles.empty()?var():var(static_cast<juce::int64>(callbackCycles[size_t(std::ceil(.99*callbackCycles.size()))-1])));''')
    path.write_bytes(source.encode("utf-8"))


def validate_diagnostic(report, rate, block, native, mmcss):
    if report.get("diagnostic_mmcss_requested") is not mmcss or report.get("diagnostic_mmcss_applied") is not mmcss:
        raise ValueError("Requested Windows scheduling mode not confirmed")
    if report.get("worker_cycle_samples") != report.get("planned_blocks") or not isinstance(report.get("worker_cycles_p99"), int) or report["worker_cycles_p99"] <= 0:
        raise ValueError("Missing Windows CPU cycle evidence")
    if any(not isinstance(x.get("worker_cpu_cycles"), int) or x["worker_cpu_cycles"] < 0 for x in report.get("deadline_miss_details", [])):
        raise ValueError("Missing missed-callback CPU cycles")
    validate_report(report, rate, block, native)


def run(args):
    digest, bundle = extract_verified(args.archive.resolve(), args.out / "package", args.source, args.run_id, args.attempt)
    outcomes = []
    # Same binary, fixture, rate, block size, duration and editor lifecycle.
    # Keep this matrix separate from the unmodified strict-gate reports.
    for rate, block, native in CASES[-2:]:
        for mmcss in (False, True):
            case = f"{rate}-{block}-{'native' if native else 'legacy'}-{'mmcss' if mmcss else 'normal'}"
            out = args.out / case
            out.mkdir()
            config = out / "fixture.json"
            config.write_text(json.dumps(fixture(native)), encoding="utf-8")
            env = dict(os.environ, SKELL_DIAGNOSTIC_MMCSS="1" if mmcss else "0")
            error = None
            try:
                with (out / "host.log").open("w", encoding="utf-8") as log:
                    result = subprocess.run([str(args.host.resolve()), str(bundle.resolve()), str(out.resolve()),
                                             str(rate), str(block), str(SECONDS), str(INSTANCES), str(CYCLES),
                                             str(config.resolve())], stdout=log, stderr=subprocess.STDOUT, env=env, timeout=180)
                report = json.loads((out / "host-native.json").read_text(encoding="utf-8"))
                validate_diagnostic(report, rate, block, native, mmcss)
                if result.returncode != 0:
                    raise ValueError(f"Host exit {result.returncode}")
            except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as exc:
                error = str(exc)
            outcomes.append({"case": case, "passed": error is None, "error": error})
            print(outcomes[-1], flush=True)
    (args.out / "summary.json").write_text(json.dumps({"diagnostic_only": True, "source": args.source,
        "archive_sha256": digest, "cases": outcomes}, indent=2), encoding="utf-8")
    return 0 if all(x["passed"] for x in outcomes) else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    prepare = sub.add_parser("prepare")
    prepare.add_argument("host_source", type=Path)
    execute = sub.add_parser("run")
    for option in ("archive", "out", "host"):
        execute.add_argument("--" + option, type=Path, required=True)
    for option in ("source", "run-id", "attempt"):
        execute.add_argument("--" + option, required=True)
    args = parser.parse_args()
    if args.command == "prepare":
        prepare_host(args.host_source)
        return 0
    return run(args)


if __name__ == "__main__":
    sys.exit(main())
