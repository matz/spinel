# A stored class-value lookup needs both parent definitions without a bind.
class Base
  def f = :old
end
class Child < Base
  def f = :child
end
class Other < Base
  def f = :other
end
k = ARGV.empty? ? Child : Other
m = k.instance_method(:f)
first = m.super_method
class Base
  def f = :new
end
last = m.super_method
p first.owner, first.source_location.last
p last.owner, last.source_location.last
p first == last, last.super_method

# A fixed step before the live one must not cut off the chain.
class Leaf < Child
  def f = :leaf
end
k2 = ARGV.empty? ? Leaf : Other
leaf = k2.instance_method(:f)
p leaf.super_method.super_method.owner
