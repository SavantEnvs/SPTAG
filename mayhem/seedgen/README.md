`gen_seeds.cpp` made the committed seeds of `fuzz_load_index_file`, `fuzz_load_index_blobs`,
`fuzz_metadata` and `fuzz_quantizer` with SPTAG's own build/save API. It is not built by
`build.sh`. To regenerate, inside the commit image:

    cd /mayhem && clang++ -std=c++17 -IAnnService -I. -w mayhem/seedgen/gen_seeds.cpp \
        mayhem/build/test/AnnService_src_*.o -lzstd -lpthread -o /tmp/gen_seeds
    mkdir -p /tmp/s/{fuzz_load_index_file,fuzz_load_index_blobs,fuzz_metadata,fuzz_quantizer}/testsuite
    /tmp/gen_seeds /tmp/s
