# A store of another kind into a row of a table a block builds, where the
# table comes back out of a method that is also handed a String, or is
# built by `new` on a class only the run time knows.
def id(v) = v
id("s") if ARGV.size > 99
g = Array.new(2) { [0, 0] }
id(g)[0][1] += 0.5
p g

def pick(a, b, first)
  return a if first
  b
end
h = Array.new(2) { [1, 1] }
pick(h, "x", true)[1][0] += 0.25
p h

k = [Array, 1][0].new(2) { [0, 0] }
k[1][1] += Rational(1, 2)
p k

class Maker
  def initialize = @k = Array
  def make = @k.new(2) { [0, 0] }
  def fill = @k.new(2, [0, 0])
end
m = Maker.new.make
m[0][1] += 0.5
p m
f = Maker.new.fill
f[0][0] += 0.25
p f

# rows no such store reaches keep their Integers
n = id(Array.new(2) { [3, 4] })
n[0][1] += 1
p n
p n[0].sum
