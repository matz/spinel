# Method#==: a method and its alias are one definition.
o = Object.new
class << o
  def a = 1
  alias_method :b, :a
  def c = 1
end
p o.method(:a) == o.method(:b), o.method(:b) == o.method(:a), o.method(:a) == o.method(:c)
p o.method(:a).eql?(o.method(:b)), o.method(:a).hash == o.method(:b).hash

class K
  def x; end
  alias y x
  alias w y
  def z; end
  define_method(:dm) {}
  alias dm2 dm
  attr_reader :r
  alias r2 r
  alias old x
  def self.s; end
  class << self
    alias t s
  end
end
k = K.new
p k.method(:x) == k.method(:y), k.method(:y) == k.method(:w), k.method(:x) == k.method(:z)
p k.method(:x) == K.new.method(:y), K.instance_method(:x) == K.instance_method(:y)
p k.method(:dm) == k.method(:dm2), k.method(:r) == k.method(:r2), K.method(:s) == K.method(:t)

# an alias keeps the definition that a second def replaces
class K
  def x; end
end
p k.method(:old) == k.method(:x), k.method(:old) == k.method(:y)

# as a key of a Hash and an element of an Array
h = { k.method(:old) => 1 }
p h[k.method(:y)], h[k.method(:x)]
p [k.method(:old), k.method(:y), k.method(:x)].uniq.size, [k.method(:old)].include?(k.method(:w))

# an alias of a subclass, and of a class that includes the module
class L < K
  alias v x
  define_method(:zz, K.instance_method(:x))
end
l = L.new
p l.method(:x) == l.method(:v), l.method(:x) == l.method(:zz)
p L.instance_method(:x) == K.instance_method(:x)
module M
  def mm; end
  alias mn mm
end
class P
  include M
  alias mo mm
end
q = P.new
p q.method(:mm) == q.method(:mn), q.method(:mm) == q.method(:mo)
