# What a Method answers when it is called is an object of the program's as
# any other: a call on it finds the object's methods. A Method handed to a
# builtin as its block (`map(&K.method(:make))`), made a proc, bound from an
# UnboundMethod, or taken by a name only the run tells.
class MvBox
  attr_reader :v
  def initialize(v) = @v = v
  def self.make(v) = new(v)
  def twice = MvBox.new(@v * 2)
  def label = "box #{@v}"
end
class MvHolder
  attr_reader :box
  def initialize(b) = @box = b
end
def mv_top(v) = MvBox.new(v + 100)

a = [1, 2, 3].map(&MvBox.method(:make))
p a.first.label, a.map(&:v)
b = [1, 2].map(&method(:mv_top))
p b.last.label
m = MvBox.method(:make)
c = [4, 5].map(&m)
p c[0].label, c[1].v
pr = MvBox.method(:make).to_proc
d = [6].map(&pr)
p d.first.label
# an instance's method that answers another object
tw = MvBox.new(7).method(:twice)
e = [0, 0].map { tw.call }
p e.first.label
f = [MvBox.new(1), MvBox.new(2)].map(&:twice)
p f.last.label
# an attr_reader's Method answers the ivar's object
h = MvHolder.new(MvBox.new(9))
rd = h.method(:box)
g = [1].map { rd.call }
p g.first.label
g2 = [1].map { |_| rd.call }.first
p g2.v
# an UnboundMethod, bound
um = MvBox.instance_method(:twice)
bm = um.bind(MvBox.new(10))
i = [nil].map { bm.call }
p i.first.label
# a name only the run tells
name = ARGV.empty? ? :make : :other
j = [11].map(&MvBox.method(name))
p j.first.label
l = [14].each_with_object([]) { |x, acc| acc << MvBox.method(:make).call(x) }
p l.first.label
p [15].flat_map(&MvBox.method(:make)).first.label
p [16, 17].filter_map(&MvBox.method(:make)).last.label
