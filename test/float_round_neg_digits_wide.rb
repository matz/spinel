# spinel: int64
# A Float past 2**53 rounded at a negative digit count is the Integer it holds,
# rounded as an Integer: dividing by the power of ten in double dropped the low
# digits, so the answer was no multiple of it.

p 123456789012345678.0.round(-2)
p 965300799820289024.0.floor(-3)
p 965300799820289024.0.ceil(-3)
p 965300799820289024.0.truncate(-3)
p -965300799820289024.0.floor(-3)
p -965300799820289024.0.ceil(-3)
p -965300799820289024.0.truncate(-3)
p -123456789012345678.0.round(-2)
p 9007199254740993.0.round(-1)
p 123456789012345678.0.round(-2, half: :even)
p 123456789012345678.0.round(-2, half: :down)

# round truncates first, as CRuby does, so a fraction never breaks a tie
p 25.5.round(-1, half: :even)
p 25.5.round(-1, half: :down)
p 35.0.round(-1, half: :even)
p 15.5.round(-1)
p -10.5.floor(-1)
p 10.5.ceil(-1)

# the digit count known only at run time
n = -2
p 123456789012345678.0.round(n)
p 965300799820289024.0.floor(n - 1)
p 965300799820289024.0.ceil(n - 1)
p 2.5.round(n + 2)

# a receiver in a boxed slot
x = [123456789012345678.0, 1].first
p x.round(-2)
p x.floor(-3)
p x.ceil(-3)
p x.truncate(-3)
p x.round(-2, half: :even)
h = :even
p 123456789012345678.0.round(-2, half: h)
