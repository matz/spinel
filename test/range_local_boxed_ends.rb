# A Range whose ends are locals holding boxed values: a write of the local
# that reads an element of a mixed Array, or binds a Float or a String,
# makes the Range one only the values at run time decide. Under
# --int-overflow=promote, too, it bisects a Float range and walks a String
# one as CRuby does.

lo = [0.5, 0, nil][ARGV.size]
hi = [9.5, 10, nil][ARGV.size]
p (lo...hi).bsearch { |f| f >= 2.5 }
p (lo..hi).bsearch { |f| f >= 100 }

x = 0.5
x = 1 if ARGV.size > 5
y = [3, 4.5, nil][ARGV.size]
p (x..y).bsearch { |f| f >= 2.5 }

s = "a"
s = 1 if ARGV.size > 5
t = ["c", 4, nil][ARGV.size]
p (s..t).to_a

i = [2, "x", nil][ARGV.size]
j = [6, "y", nil][ARGV.size]
p (i..j).to_a
