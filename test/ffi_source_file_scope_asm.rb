# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# A file-scope asm statement in C the program includes, such as the
# `__asm__(".symver ...")` FreeBSD's <stdlib.h> declares, is a header item
# of the --incremental split. The directive there is several adjacent string
# literals, as <stdlib.h> builds it; Mach-O's assembler has no .symver.
module L
  ffi_source <<~C
    __asm__("");
    __asm__("" "");
    #ifdef __ELF__
    extern long twice_old(long);
    __asm__(".symver " "twice_old" ", " "twice_alias" "@" "V1");
    #endif
    long twice(long n) { return 2 * n; }
  C
  ffi_func :twice, [:long], :long
end
p L.twice(21)
