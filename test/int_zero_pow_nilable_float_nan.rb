# An Integer zero raised to a Float NaN in a local that may also hold nil, by ** or pow, is 0.0 as CRuby's
# fix_pow answers.
a = 0
b = Float::NAN
b = nil if ARGV.size > 99
p a ** b
p a.pow(b)
p 0 ** b
c = Float::NAN if ARGV.size < 100
p 0 ** c
p a.pow(Float::NAN)
p 3 ** b, 0 ** 2.5, 2 ** -1.0
d = 2.5
d = nil if ARGV.size > 99
p 0 ** -d, 4.pow(d)
