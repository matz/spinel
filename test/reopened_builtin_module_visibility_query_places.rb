# Where the query runs, and what comes ahead of the reopened module:
# a method body called only before the word, a builtin's own method.

def early = Hash.method_defined?(:min_by)
def late = Hash.method_defined?(:min_by)
p early
2.times { p Hash.method_defined?(:min_by) }

module Enumerable
  private :min_by
  private :map
end
p late
2.times { p Hash.method_defined?(:min_by) }

# Array has a map of its own, ahead of the module the class includes again
class Row < Array; include Enumerable; end
p Row.method_defined?(:map), Row.new.respond_to?(:map)
p Row.method_defined?(:min_by), Row.new.respond_to?(:min_by)

# the other ranges and an Enumerator
p((1.0..2.0).respond_to?(:min_by), ("a".."b").respond_to?(:min_by))
p [1].each.respond_to?(:min_by), [1].each.respond_to?(:max_by)

# a step's sequence has a first of its own; a chain has no next at all
module Enumerable; private :first; end
class Enumerator; private :next; end
p (1..3).step.respond_to?(:first), 1.step(9, 2).respond_to?(:first)
p (1..3).step.respond_to?(:min_by)
chain = [1].each + [2].each
p chain.respond_to?(:next), chain.respond_to?(:next, true), chain.respond_to?(:min_by)
p [1].each.respond_to?(:next), [1].each.respond_to?(:next, true)
def first?(e) = e.respond_to?(:first) ? :yes : :no
p first?([1].each), first?((1..3).step), first?(chain)
p [1].each.respond_to?(:first, false), (1..3).step.respond_to?(:first, false), [1].each.respond_to?(:first, true)
