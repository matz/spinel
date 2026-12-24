# An Array index that a program method hands back, which may be an
# ArithmeticSequence: every step-th element, read or held in a local.
def id(v) = v
def evens = (0..).step(2)

id("emi") if ARGV.size > 99
a = [1, 2, 3, 4, 5]
p a[id((1..).step(2))]
x = id((1..).step(2))
p a[x]
p a[evens]
p a[id(2)]
p a[id(1..2)]
w = %w[a b c d e]
p w[id((0..3).step(3))]
# a local written from a method's answer on itself
def bump(v, n)
  return nil if n > 2
  v
end
def walk(a, n)
  act = n > 5 ? "x" : 1
  out = []
  while act = bump(act, n)
    out << a[act]
    n += 1
  end
  out
end
p walk(a, 1)
