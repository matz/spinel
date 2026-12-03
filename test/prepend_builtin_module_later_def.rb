# A class that prepends a builtin module (Comparable, Enumerable, Kernel),
# then is reopened with a new version of one of its methods: a call made
# before the reopening reaches the version in effect there. The module has
# no method of that name, so it holds none of its versions.
class H
  prepend Comparable
  def baz = "old"
end
h = H.new
p h.baz
p h.send(:baz)
p h.method(:baz).call
class H
  def baz = "new"
end
p h.baz
p h.send(:baz)
p h.method(:baz).call

class E
  prepend Enumerable
  def each = yield(1)
  def tag = "e1"
end
p E.new.tag
class E
  def tag = "e2"
end
p E.new.tag
p E.new.map { |x| x + 1 }

class K
  prepend Kernel
  def tag = "k1"
end
p K.new.tag
class K
  def tag = "k2"
end
p K.new.tag

# a prepend that never runs changes nothing either
class C
  prepend Comparable if ARGV.size > 99
  def tag = "c1"
end
p C.new.tag
class C
  def tag = "c2"
end
p C.new.tag

# Comparable's own methods still answer ahead of the class's
class V
  prepend Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def label = "v#{v}"
end
a = V.new(1)
b = V.new(2)
p a.label, a < b, b.between?(a, b)
class V
  def label = "w#{v}"
end
p a.label, a.clamp(b, b).v
