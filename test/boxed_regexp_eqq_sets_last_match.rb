# An explicit === on a receiver that may hold a Regexp or another value
# sets $~ when it is a Regexp, as a typed one does.
def ce(r, o)
  x = (r === o)
  [x, $~ && $~[0]]
end
ce(1, 2) if ARGV.size > 99
p ce(/la/, "abla")
p ce(/zz/, "abla")
p ce(/(b)l/, :abla), $~
p ce(/a/, 5)
def cf(r, o) = [r === o, $~ && $~[1]]
p cf(/(\d+)/, "x42"), cf((1..3), 2)
p cf(Integer, 3)
