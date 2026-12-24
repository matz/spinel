# spinel: int64
# The checksums of two strings combined into that of both, the version (that
# of the installed zlib is the machine's, so only its form is asked) and
# the constants of the zlib that CRuby is built with.
require "zlib"
def try
  p yield
rescue TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
["", "a", "hello", "x" * 70000].repeated_permutation(2) do |a, b|
  p [Zlib.crc32_combine(Zlib.crc32(a), Zlib.crc32(b), b.bytesize) == Zlib.crc32(a + b),
     Zlib.adler32_combine(Zlib.adler32(a), Zlib.adler32(b), b.bytesize) == Zlib.adler32(a + b)]
end
[[1, 2, 0], [123456789, 987654321, 1000], [4294967295, 4294967295, 100000], [-1, 2, 3],
 [1 << 40, 2, 3], [1, 2, -1], [5, 7, 1 << 33], [5, 7, 1 << 61], [1, 2, 1.5]].each do |a, b, n|
  p [Zlib.crc32_combine(a, b, n), Zlib.adler32_combine(a, b, n)]
end
p Zlib.adler32_combine(0xffffffff, 0xffffffff, 65521), Zlib.adler32_combine(0, 0, 65520)
try { Zlib.crc32_combine(1, 2, "x") }
try { Zlib.crc32_combine(nil, 2, 1) }
try { Zlib.adler32_combine(1, 2, :a) }
try { Zlib.crc32_combine(1 << 70, 2, 3) }
try { Zlib.adler32_combine(1, 2, 1 << 70) }
p Zlib::VERSION, [Zlib::ZLIB_VERSION, Zlib.zlib_version].all?(/\A1\.\d+(\.\d+)*\z/)
p Zlib::RLE, Zlib::FIXED
p [Zlib::OS_MSDOS, Zlib::OS_AMIGA, Zlib::OS_VMS, Zlib::OS_UNIX, Zlib::OS_VMCMS, Zlib::OS_ATARI,
   Zlib::OS_OS2, Zlib::OS_MACOS, Zlib::OS_ZSYSTEM, Zlib::OS_CPM, Zlib::OS_TOPS20, Zlib::OS_WIN32,
   Zlib::OS_QDOS, Zlib::OS_RISCOS, Zlib::OS_UNKNOWN]
