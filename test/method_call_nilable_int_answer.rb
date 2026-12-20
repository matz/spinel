# A Method's call answers a builtin's value that may be nil, kept in a
# local or used in a parenthesized expression.
x = 0.method(:nonzero?).call
p x
p((nil; 0.method(:nonzero?).call))
p((nil; 3.method(:nonzero?).call))
m = 5.method(:nonzero?)
y = m.call
p y + 1
