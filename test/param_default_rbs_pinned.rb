# A method with an inline RBS signature keeps a default that reads the
# caller's block or an earlier default's local at the call site, so
# --strict-rbs still compiles it. A default that needs the method's own
# locals (a lambda that reads a parameter) still runs in the method.

#: (?bool) -> bool
def bg(x = block_given?) = x

#: (?Integer, ?Integer) -> Integer
def n(a = (y = 1), b = y) = a + b

#: (Integer, ?untyped) -> untyped
def capture(a, read = -> { a })
  a = 9
  read.call
end
p bg
p n(5, 6)
p capture(1)
