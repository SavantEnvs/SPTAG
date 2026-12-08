#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Runs upstream's Boost.Test suite (Test/src, built by build.sh as mayhem/bin/SPTAGTest), one test
# case per process in its own scratch directory (the cases write their indexes to the cwd), up to
# $MAYHEM_JOBS at a time. AlgoTest builds, saves, reloads, searches, adds to and deletes from KDT, BKT
# and SPANN indexes and checks the neighbours' metadata against known answers; Filter/IterativeScan/
# Concurrent/Perf/ReconstructIndexSimilarity/SPFresh build their own data and check the index API's
# results; Distance/SIMD/helper cases check values against expected ones.
#
# Left out, each checked by running it in the commit image:
#  - SSDServingTest/*: not built (needs the SSDServing tool and boost::filesystem; see build.sh).
#  - KVTest/{RocksDBTest,SPDKTest}: those backends are not built ("RocksDB is not supported in this
#    build"); KVTest/FileTest; MultiIndexScanTest/BKTTest and MultiIndexExperiment/BKTTest (read an
#    external dataset file "out1" that upstream does not ship); DistanceTest/
#    TestDistanceComputationPerformance and SPFreshTest/BenchmarkFromConfig (benchmarks). All of
#    these pass while Boost reports "did not check any assertions", so they test nothing here.
#  - SPFreshTest/{CacheTest,IndexMultiThreadedQuerySanity,IndexPersistenceAndInsertSanity,
#    IndexPersistenceAndInsertMultipleThreads,IterativeSearchPerf}: did not finish within 600 s;
#    SPFreshTest/RefineIndex took 585 s. Too slow for a build-time oracle.
RUNNER="$SRC/mayhem/bin/SPTAGTest"
[ -x "$RUNNER" ] || { echo "test.sh: $RUNNER missing (build.sh must build it)" >&2; emit_ctrf boost-test 0 1; exit 1; }
CASES="AlgoTest/KDTTest AlgoTest/BKTTest AlgoTest/SPANNTest Base64Test/Base64EncDec
CommonHelperTest/ToLowerInPlaceTest CommonHelperTest/SplitStringTest CommonHelperTest/FindTrimmedSegmentTest
CommonHelperTest/StartsWithTest CommonHelperTest/StrEqualIgnoreCaseTest IniReaderTest/IniReaderLoadTest
StringConvertTest/ConvertInt8 StringConvertTest/ConvertInt16 StringConvertTest/ConvertInt32
StringConvertTest/ConvertInt64 StringConvertTest/ConvertUInt8 StringConvertTest/ConvertUInt16
StringConvertTest/ConvertUInt32 StringConvertTest/ConvertUInt64 StringConvertTest/ConvertFloat
StringConvertTest/ConvertDouble StringConvertTest/ConvertIndexAlgoType StringConvertTest/ConvertVectorValueType
StringConvertTest/ConvertDistCalcMethod
DistanceTest/TestDistanceComputation SIMDTest/TestDistanceComputation FilterTest/BKTTest
ConcurrentTest/BKTTest ConcurrentTest/KDTTest
IterativeScanTest/BKTTest IterativeScanTest/BKTRandomTest IterativeScanTest/SPANNRandomTest
PerfTest/BKTTest PerfTest/KDTTest
ReconstructIndexSimilarityTest/BKTReconstructTest ReconstructIndexSimilarityTest/KDTReconstructTest
ReconstructIndexSimilarityTest/SPANNReconstructTest
SPFreshTest/TestLoadAndSave SPFreshTest/TestReopenIndexRecall SPFreshTest/TestInsertAndSearch
SPFreshTest/TestClone SPFreshTest/TestCloneRecall SPFreshTest/IndexSaveDuringQuery
SPFreshTest/IndexShadowCloneLifecycleKeepLast SPFreshTest/IterativeSearch"
work=$(mktemp -d "${TMPDIR:-/tmp}/sptag-test.XXXXXX")
trap 'rm -rf "$work"' EXIT

# run_case <case>: prints PASS/FAIL <case>. A case passes only when Boost ran it ("Leaving test
# case"), every assertion held ("No errors detected") and it checked at least one assertion.
run_case() {
  local c="$1" n d log
  n=$(echo "$c" | tr / _); d="$work/$n"; log="$work/$n.log"
  mkdir -p "$d"
  if (cd "$d" && OMP_NUM_THREADS=1 "$RUNNER" --run_test="$c" --log_level=test_suite) >"$log" 2>&1 \
     && grep -q "No errors detected" "$log" && grep -q "Leaving test case \"${c#*/}\"" "$log" \
     && ! grep -q "did not check any assertions" "$log"; then
    echo "PASS $c"
  else
    echo "FAIL $c"; tail -20 "$log"
  fi
  rm -rf "$d"
}
export -f run_case; export RUNNER work
results="$work/results.txt"
printf '%s\n' $CASES | xargs -P"$MAYHEM_JOBS" -I{} bash -c 'run_case "$1"' _ {} | tee "$results"
passed=$(grep -c '^PASS ' "$results"); failed=$(grep -c '^FAIL ' "$results")
expected=$(printf '%s\n' $CASES | wc -l)
[ $((passed + failed)) -eq "$expected" ] || failed=$((expected - passed))
emit_ctrf boost-test "$passed" "$failed"
