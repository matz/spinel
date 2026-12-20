# spinel: gc-stress
# The format of String#% that a parenthesized sequence ends in, an
# interpolation the argument changes the input of, stays rooted while
# the argument list is built.
w = 5
p ((nil; "%#{w}d|") % (w += 1))
r = []
3.times { |i| r << ((i; "%-#{w}s|") % ["x#{w += 1}"]) }
p r
