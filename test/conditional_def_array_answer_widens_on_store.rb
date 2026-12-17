# A method with a second version under a condition the run decides, one
# answering an Array and one another type: a store of another kind into
# the Array the first answers widens it, as for a single def.
def g = [8]
def g = 1 if ARGV.size > 99
a = g
a << "s"
p a
b = g
b << 2.5
p b

def run
  def h = [1, 2]
  def h = :x if ARGV.size > 99
  c = h
  c.push("t", nil)
  c
end
p run

class K
  def items = [3]
end
class L < K
  def items = "no"
end
k = ARGV.size > 99 ? L.new : K.new
d = k.items
d << :sym
p d
