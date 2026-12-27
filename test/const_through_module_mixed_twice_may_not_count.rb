# A module mixed in twice, once in a way that may not count (a prepend under a
# condition that does not run, or an include of a module the ancestors may
# hold already): a constant lookup meets the module in every run, and finds
# its constant ahead of the superclass's
class Base; X = :base; end
module B2; end
module A2
  prepend B2 if ARGV.size > 99
  include B2
end
module B2
  Y = :b2
end
class J < Base; include A2; end
class Base; Y = :basey; end
p J.const_get(:Y), J::Y

module Mix; Item = 1; end
class Parent
  prepend Mix if ARGV.size > 99
  class Item; end
end
class Child < Parent
  include Mix
end
p Child.const_get(:Item), Child::Item
class Child
  p Item
end
