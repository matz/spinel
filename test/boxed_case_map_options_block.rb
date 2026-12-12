# upcase, downcase, capitalize and swapcase given options and a block, on a
# String or Symbol read out of a mixed Array (so boxed): the call ignores the
# block and checks the options, as on a typed receiver and in CRuby. It raised
# NoMethodError naming String or Symbol; without the block it answered.
def t
  yield
rescue ArgumentError, TypeError, NoMethodError => e
  p [e.class, e.message]
end

def run(k)
  s = [+"aBc", 1][k]
  y = [:aBc, 1][k]
  p s.upcase(:ascii) { raise "never" }, s.downcase(:fold) { raise "never" }
  p s.capitalize(:turkic) { }, s.swapcase(:turkic, :lithuanian) { }
  p y.upcase(:ascii) { }, y.downcase(:ascii) { }, y.capitalize(:ascii) { }, y.swapcase(:ascii) { }
  p y.downcase(:ascii) { break :cut }
  pr = proc { raise "never" }
  p s.upcase(:ascii, &pr), y.swapcase(:ascii, &nil)

  # the options are checked as without the block
  t { s.upcase(:fold) { } }
  t { y.downcase(7) { } }
  t { s.capitalize(:ascii, :turkic) { } }
  t { y.swapcase(:ascii, :ascii, :ascii) { } }
  o = [1, pr][k]
  t { y.upcase(:ascii, &o) }

  # the receiver and the options run once, in order, and the block never
  log = []
  x = (log << 1; s).upcase((log << 2; :ascii)) { log << :ran; break 0 }
  p [x, log]
  t { (log << 3; y).capitalize((log << 4; :bogus)) { break 0 } }
  p log

  n = [nil, 1][k]
  t { n.downcase(:ascii) { } }
end

run(ARGV.size)
