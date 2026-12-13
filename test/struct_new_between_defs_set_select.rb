# `nodes.select` on a Set parameter resolved to the private Kernel#select
# ("private method 'select' called for an instance of Set"), and the rest of
# Enumerable's names reported undefined, when every part of this shape held:
#
#   - the method `m` is defined after a `Struct.new` expression in the same
#     class body,
#   - `m`'s only reachable caller is a method the runtime calls implicitly
#     (`initialize`, `initialize_copy`, `method_missing`, `inherited`),
#   - the argument at that call site is the result of a method defined
#     inside `class Set`'s body in packages/set/set.rb (`to_set`, `Set[]`,
#     `add`, `merge`, `-`, `+`, ...). A `Set.new` argument does not trigger it.
#
# The receiver's flow set is the same in the passing and failing shapes
# ({Set, StructAnon, Class(Set), any}); the difference is which method the
# versioned record binds `select` to.
require "set"
class G
  def initialize(members)
    m(members.to_set)
  end
  Struct.new(:x)
  def m(nodes)
    p nodes.select { |n| n > 0 }
  end
end
G.new([-1, 0, 1, 2, 3])
