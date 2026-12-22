# method_defined? and its kin on a builtin class see the methods the program adds to a module or superclass of it
p Time.method_defined?(:cmp_added)

module Comparable
  def cmp_added = 1
  private def cmp_hidden = 2
end
module Enumerable
  def enum_added = 3
end
class Numeric
  def num_added = 4
end

p Time.method_defined?(:cmp_added), String.method_defined?(:cmp_added), Integer.method_defined?(:cmp_added)
p Range.method_defined?(:enum_added), Array.method_defined?(:enum_added), Hash.method_defined?(:enum_added)
p Integer.method_defined?(:num_added), Float.public_method_defined?(:num_added)
p Time.method_defined?(:cmp_hidden), Time.private_method_defined?(:cmp_hidden), Time.public_method_defined?(:cmp_added)
p Time.method_defined?(:enum_added), Array.method_defined?(:cmp_added), String.method_defined?(:num_added)
p Time.method_defined?(:cmp_added, false)
p Time.at(0).cmp_added, (1..2).enum_added, 1.num_added

# a def that has not run adds nothing: a branch or block not taken, or a def below the query
Comparable.class_eval { def cmp_branch = 1 } if ARGV.size > 5
[].each { Comparable.class_eval { def cmp_block = 1 } }
p Time.method_defined?(:cmp_branch), Time.method_defined?(:cmp_block)
p Time.method_defined?(:cmp_below)
module Comparable
  def cmp_below = 1
end
p Time.method_defined?(:cmp_below)

# a query in a method body sees a def above it
module Comparable
  def cmp_body = 1
end
def body_query = Time.method_defined?(:cmp_body)
p body_query
