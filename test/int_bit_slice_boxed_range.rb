# Integer#[] with a Range held in a value of more than one kind is the bit
# field, as a Range written in place is; an Integer there is one bit. A
# beginless Range is 0 when the bits up to its end are all 0.

r = [2..6, nil][0]
p 333[r]
p 333[[2.., 1][0]]
p 333[[2...6, 1][0]]
p 333[[6..2, 1][0]]
p 333[[-2..3, 1][0]]
p (-5)[[1.., 1][0]]
p 333[[3, 2..6][0]]
p 333[[3, 2..6][1]]

q = 2..6
q = nil if ARGV.size > 99
p 333[q]

p((333[[..3, 1][0]] rescue $!))
p 336[[..3, 1][0]]
p 336[[...4, 1][0]]
p 333[[..-1, 1][0]]
p((333[..3] rescue $!))
p 336[..3]
p 333[..-1]
p 0[..100]
p(((-1)[..3] rescue $!))

def bits(n, i) = n[i]
bits(1, "x") if ARGV.size > 99
p bits(333, 2..6)
p bits(333, 0)
p bits(333, 2)
