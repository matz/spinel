# String#[] / #slice with two arguments on a parenthesized receiver: the
# receiver, then the start, then the length, as CRuby runs them.
s = "abcdef"
p((puts "r"; s)[@c = 1, @c += 1])
p((puts "r2"; s).slice(@d = 2, @d += 1))
p((Object.new; s)[@e ||= 1, @e += 1])
x = (puts "r3"; s)
p x[@f = 0, @f += 2]
