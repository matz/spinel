# Rounding methods with a negative digit count on a Bignum held in a value
# that may also be nil round to that power of ten, as the typed path does.
x = 2**70 + 123
y = x
y = nil if ARGV.size > 99
p y.truncate(-2), y.floor(-2), y.round(-2), y.ceil(-2)

n = -(2**70 + 153)
m = n
m = nil if ARGV.size > 99
p m.truncate(-2), m.floor(-2), m.round(-2), m.ceil(-2)

# a tie goes away from zero on either side
t = 2**70 + 126
u = -(2**70 + 126)
p t.round(-2), u.round(-2)
w = [t, nil][0]
v = [u, nil][0]
p w.round(-2), v.round(-2)

# a digit count at or above zero answers the receiver
p y.round(0), y.floor(3), y.ceil(1), y.truncate(0)
