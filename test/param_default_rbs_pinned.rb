# A method with an inline RBS signature keeps a default that reads the
# caller's block or an earlier default's local at the call site, so
# --strict-rbs still compiles it.

#: (?bool) -> bool
def bg(x = block_given?) = x

#: (?Integer, ?Integer) -> Integer
def n(a = (y = 1), b = y) = a + b

p bg
p n(5, 6)
