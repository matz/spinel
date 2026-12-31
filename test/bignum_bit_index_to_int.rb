# A Bignum's one-bit read n[i] with an index known only at run time: a value
# that is not a Range converts through to_int (here Object's own), and a
# Range reads a field.
class Object; def to_int = 2; end
i = [:x, 0][ARGV.length]
p((2**70 + 4)[i])
j = ["s", 0][ARGV.length]
p((2**70 + 4)[j])
k = [2**80, 0][ARGV.length]
p((2**70 + 4)[k], (-(2**70))[k])
r = [1..3, 0][ARGV.length]
p((2**70 + 14)[r])
m = [nil, 0][ARGV.length]
p(((2**70)[m] rescue $!.class))
f = [1.5, 0][ARGV.length]
p((2**70 + 2)[f])
