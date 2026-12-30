class Bag
  def first = 3
  def max = 4
end
def m(v) = [v.first, v.max]
first_o = Bag.new
p m(first_o)
def first_o.first = 9
p m(first_o), m(Bag.new)
def first_o.max = 10
p m(first_o)
# a def that never runs, and ones run out of their order
class Bag
  def first = 3
  def max = 4
  def last = 5
end
def m(v) = [v.first, v.max, v.last]
def run(k)
  o = Bag.new
  def o.first = 9 if k == 1
  def o.max = 10 if k > 0
  p m(o)
  def o.last = 11
  p m(o), o.first, o.max, o.last
end
run(0)
run(1)
run(2)
[1, 2].each do |i|
  o = Bag.new
  p m(o)
  def o.last = 1
  p m(o)
  def o.first = 2
  p m(o)
end
