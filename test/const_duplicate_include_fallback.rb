# Repeating an inherited include does not move it before Parent.
module Labels
  X = "module" if ARGV.empty?
end
class Parent
  include Labels
  X = "parent"
end
class Child < Parent
  include Labels unless ARGV.empty?
end
class Other < Parent
  include Labels
end
class EarlyParent
  X = "early"
end
class EarlyChild < EarlyParent
  include Labels
end
class EarlyParent
  include Labels
end
class Prepended < Parent
  prepend Labels if ARGV.empty?
end
p Child::X, Child.const_get(:X)
p Other::X, Other.const_get(:X)

p EarlyChild::X, EarlyChild.const_get(:X)
p Prepended::X, Prepended.const_get(:X)
