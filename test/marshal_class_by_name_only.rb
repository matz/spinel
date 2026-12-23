# A class or module Spinel holds by name only (File::Constants, File::Stat)
# loads back through Marshal as itself, and a path that names nothing raises
# CRuby's ArgumentError naming the path up to the segment that fails.
k = [File::Constants, 1].first
def ld(t, n) = Marshal.load("\x04\b#{t}#{(n.bytesize + 5).chr}#{n}")
s = Marshal.dump(k)
p s.bytes.first(3)
p Marshal.load(s) == File::Constants
p Marshal.load(Marshal.dump(Comparable)) == Comparable
p(begin; Marshal.load("\x04\bm\x0DNo::Such"); rescue ArgumentError => e; e.message; end)
p(begin; Marshal.load("\x04\bc\x14File::Constants"); rescue ArgumentError => e; e.message; end)
p(begin; ld("m", "Nope"); rescue ArgumentError => e; e.message; end)
p(begin; ld("m", "File::Nope"); rescue ArgumentError => e; e.message; end)
p(begin; ld("m", "Nope::File"); rescue ArgumentError => e; e.message; end)
p(begin; ld("c", "File::Stat") == File::Stat; rescue ArgumentError => e; e.message; end)
