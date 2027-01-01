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
