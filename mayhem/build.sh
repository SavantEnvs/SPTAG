#!/usr/bin/env bash
# mayhem/build.sh — builds the SPTAG core library twice (sanitized for the fuzz harnesses, normal
# flags for upstream's Boost.Test suite), then the harnesses, their standalone reproducers and
# the test runner. Re-runnable and offline: every dependency is an apt package in the image.
#
# Upstream's CMake is not used: CMakeLists.txt stops with "Unrecognized compiler" for clang,
# overwrites CMAKE_CXX_FLAGS and builds every tool and wrapper. This compiles the same source
# list as upstream's SPTAGLibStatic (AnnService/src/Core + AnnService/src/Helper, without the
# SPDK backend, which upstream also leaves out by default), with the AVX flags upstream gives
# only to its DistanceUtils files.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export CC CXX
# UBSan's `alignment` check is relaxed (only it; ASan and the rest of UBSan stay halting): SPTAG
# reads its packed on-disk and wire formats through misaligned typed pointers by design (e.g.
# VectorIndex::LoadIndex hands MemMetadataSet a u64 offset table at blob+4; SimpleSerialization
# reads u32s at odd offsets), so every valid metadata/packet input would stop there.
[ -z "$SANITIZER_FLAGS" ] || SANITIZER_FLAGS="$SANITIZER_FLAGS -fno-sanitize=alignment"

cd "$SRC"
B="$SRC/mayhem/build"          # gitignored (mayhem/.gitignore)
mkdir -p "$B/fuzz" "$B/test" "$SRC/mayhem/bin"

LIB_SRCS=$(find AnnService/src/Core AnnService/src/Helper -name '*.cpp' ! -name 'ExtraSPDKController.cpp' | LC_ALL=C sort)
SERVER_SRCS="AnnService/src/Server/QueryParser.cpp AnnService/src/Socket/Packet.cpp AnnService/src/Socket/RemoteSearchQuery.cpp AnnService/src/Socket/Common.cpp AnnService/src/Server/SearchExecutionContext.cpp AnnService/src/Server/ServiceSettings.cpp"
COMMON_FLAGS="-std=c++17 -IAnnService -I. -Wno-unknown-pragmas -w"
SIMD_FLAGS="-mavx2 -mavx -msse -msse2 -mavx512f -mavx512bw -mavx512dq"

# compile <outdir> <flags...> : compiles LIB_SRCS + SERVER_SRCS into <outdir>/*.o in parallel.
compile() {
  local out="$1"; shift
  local flags="$*"
  for s in $LIB_SRCS $SERVER_SRCS; do
    local extra=""
    case "$s" in
      */DistanceUtils.cpp|*/SIMDUtils.cpp|*/InstructionUtils.cpp) extra="$SIMD_FLAGS" ;;
    esac
    printf '%s\0%s\0%s\0' "$s" "$out/$(echo "$s" | tr '/' '_').o" "$extra"
  done | xargs -0 -n3 -P"$MAYHEM_JOBS" sh -c '"$CXX" '"$flags"' $3 -c "$1" -o "$2"' sh
}

# 1) Sanitized library for the harnesses.
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link $COMMON_FLAGS"
compile "$B/fuzz" $FUZZ_FLAGS
rm -f "$B/libsptag_fuzz.a"
ar rcs "$B/libsptag_fuzz.a" "$B"/fuzz/*.o

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$B/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"
HARNESSES="fuzz_load_index_file fuzz_load_index_blobs fuzz_vector_reader fuzz_quantizer fuzz_metadata fuzz_query_parser fuzz_packet"
for h in $HARNESSES; do
  $CXX $FUZZ_FLAGS -I"$SRC/mayhem/harnesses" -c "$SRC/mayhem/harnesses/$h.cpp" -o "$B/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$B/$h.o" "$B/lsan_off.o" \
      "$B/libsptag_fuzz.a" -lzstd -lpthread -lm -o "$SRC/mayhem/bin/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$B/$h.o" "$B/standalone_main.o" "$B/lsan_off.o" \
      "$B/libsptag_fuzz.a" -lzstd -lpthread -lm -o "$SRC/mayhem/bin/$h-standalone"
done

# 3) Upstream's Boost.Test suite (Test/src), normal flags: every test file except SSDServingTest,
# which calls SSDServing::BootProgram (the separate AnnService/src/SSDServing tool) and
# boost::filesystem, neither of which is part of the core library.
TEST_FLAGS="-O2 $COVERAGE_FLAGS $COMMON_FLAGS -ITest -DBOOST_TEST_DYN_LINK"
compile "$B/test" $TEST_FLAGS
TEST_SRCS="main AlgoTest Base64HelperTest CommonHelperTest ConcurrentTest DistanceTest FilterTest IniReaderTest
IterativeScanTest KVTest MultiIndexExperiment MultiIndexScanTest PerfTest ReconstructIndexSimilarityTest SIMDTest
SPFreshTest StringConvertTest TestDataGenerator"
for t in $TEST_SRCS; do
  printf '%s\0' "$t"
done | xargs -0 -n1 -P"$MAYHEM_JOBS" sh -c '"$CXX" '"$TEST_FLAGS"' -c "Test/src/$1.cpp" -o "'"$B"'/test/Test_$1.o"' sh
$CXX $COVERAGE_FLAGS "$B"/test/*.o -lboost_unit_test_framework -lzstd -lpthread -lm -o "$SRC/mayhem/bin/SPTAGTest"
echo "build.sh: done"
