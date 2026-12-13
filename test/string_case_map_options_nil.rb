# upcase, downcase, capitalize, swapcase and their `!` forms given options,
# on a String that may be nil and is: nil has none of these methods, so
# CRuby raises NoMethodError, after the receiver and the arguments ran,
# whatever the options are. Spinel checked the options first and raised
# ArgumentError for a bad one when it held the receiver in a temp: one
# read out of an Array, or a computed one with a block.
def t
  p yield
rescue ArgumentError, NoMethodError => e
  p [e.class, e.message]
end

def run(k)
  r = k == 0 ? nil : +"aBc"
  o = [7, :bogus, :ascii, :turkic][k * 2, 4]
  t { [r][0].upcase!(7) }
  t { [r][0].downcase!(:bogus) }
  t { [r][0].capitalize!(1, 2) }
  t { [r][0].swapcase!(:turkic, :ascii) }
  t { [r][0].upcase(o[0]) }
  t { [r][0].downcase(*o[0, 1]) }
  t { [r][0].swapcase!(*o[0, 3]) }
  t { [r][0].upcase!(7) { } }
  t { [r][0].capitalize(:bogus) { } }

  # the receiver and the arguments run once, in order, and the block never
  log = []
  t { (log << 1; r).downcase!((log << 2; o[0])) { log << :ran } }
  t { (log << 3; r).swapcase!((log << 4; o[1]), (log << 5; :ascii)) { log << :ran } }
  p log

  # a String still checks them
  s = +"aBc"
  t { [s][0].upcase!(7) }
  t { [s][0].swapcase!(:turkic, :ascii) }
  t { s.capitalize!(:bogus) { } }
  t { [s][0].downcase!(o[2 - k * 2] || :ascii) }
  p s
end

run(ARGV.size)
