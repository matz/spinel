# respond_to? and defined? of an instance of a class over Array, String or
# Hash read the class of the object, which is the builtin's own value.
class A < Array; end
class B < A
  def only_b = 1
end
class S < String; end
class S2 < S
  def only_s = 1
end
class H < Hash; end
class H2 < H
  def only_h = 1
end
def ask(x) = [x.respond_to?(:only_b), x.respond_to?(:push), x.respond_to?(:nope)]
def asks(x) = [x.respond_to?(:only_s), x.respond_to?(:upcase), x.respond_to?(:nope)]
def askh(x) = [x.respond_to?(:only_h), x.respond_to?(:key?), x.respond_to?(:nope)]
p ask(A.new([1])), ask(B.new([1]))
p asks(S.new("a")), asks(S2.new("b"))
p askh(H.new), askh(H2.new)
class A
  def me = respond_to?(:only_b)
end
p A.new.me, B.new.me

# (a method the class defines later: the builtin's answers before it)
class L < Array; end
class L2 < L; end
l = L.new([3, 1])
m = L2.new([4])
p defined?(l.first), l.respond_to?(:first), defined?(m.first), m.respond_to?(:first)
p l.first, m.first
class L
  def first = :mine
end
p defined?(l.first), l.respond_to?(:first), defined?(m.first), m.respond_to?(:first)
p l.first, m.first
