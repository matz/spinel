# A proc or a forwarded block that stores into its parameter: the container
# it was handed holds the new element's class, whose own method a call on
# the element reaches.
class A
  def tag = :a
end
class B
  def tag = :b
end
class C
  def tag(x) = :c
end
class CA
  def self.tag = :ca
end
class CB
  def self.tag = :cb
end
p C.new.tag(1)

add = proc { |x| x << B.new }
a = [A.new]
a.tap(&add)
p a.last.tag

b = [A.new]
[b].each(&add)
p b.last.tag

$c = [CA]
$c.then(&proc { |x| x << CB })
p $c.last.tag

d = [A.new]
[1].each_with_object(d, &proc { |i, m| m << B.new })
p d.last.tag

e = [A.new]
[1, 2].inject(e, &proc { |m, i| m << B.new; m })
p e.last.tag

def tapped(z, &blk) = z.tap(&blk)
f = [A.new]
tapped(f) { |x| x << B.new }
p f.last.tag

def yielded(z) = yield(z)
g = [A.new]
yielded(g, &add)
p g.last.tag

def in_array(z, &blk) = [z].each(&blk)
h = [A.new]
in_array(h) { |x| x << B.new }
p h.last.tag

class Up
  def go(z) = yield(z)
end
class Down < Up
  def go(z, &blk) = super(z, &blk)
end
i = [A.new]
Down.new.go(i) { |x| x << B.new }
p i.last.tag

class List
  include Enumerable
  def initialize(l) = @l = l
  def each(&blk) = @l.each(&blk)
end
j = [A.new]
List.new([j]).each { |x| x << B.new }
p j.last.tag

k = [A.new]
k.instance_exec(k) { |x| x << B.new }
p k.last.tag

# through what a builtin answers on the parameter
def with(outer, pr)
  outer.each(&pr)
end
l = [A.new]
with([[l]], proc { |x| x.first << B.new })
p l.last.tag
m = [A.new]
with([[m]], proc { |x| x.fetch(0) << B.new })
p m.last.tag
n = [A.new]
with([{ k: n }], proc { |x| x.values.first << B.new })
p n.last.tag
o = [A.new]
with([o], proc { |x| x.concat([B.new]) })
p o.last.tag
q = [A.new]
with([q], proc { |*xs| xs[0] << B.new })
p q.last.tag
r = { k: A.new }
r.tap(&proc { |x| x[:j] = B.new })
p r[:j].tag
