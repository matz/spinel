# A visibility word in a reopened builtin module or class answers for the
# builtin classes under it, as a word of the class's own does.

p Hash.method_defined?(:min_by), Array.private_method_defined?(:min_by)

module Enumerable
  private :min_by
  protected :each_entry
  private :map
  undef_method :each_cons
  def added = 1
  def hidden = 2
  private :hidden
end

p Hash.method_defined?(:min_by), Hash.private_method_defined?(:min_by)
p Array.method_defined?(:min_by), Hash.public_method_defined?(:min_by)
p Range.method_defined?(:min_by), Struct.private_method_defined?(:min_by)
p Hash.private_method_defined?(:min_by, false)
p Hash.method_defined?(:each_entry), Hash.protected_method_defined?(:each_entry), Hash.public_method_defined?(:each_entry)
# Array has a map of its own, Hash does not
p Array.method_defined?(:map), Hash.method_defined?(:map)
p Hash.method_defined?(:each_cons), Array.private_method_defined?(:each_cons)
p Hash.method_defined?(:added), Hash.method_defined?(:hidden), Hash.private_method_defined?(:hidden)
# names the module leaves alone
p Hash.method_defined?(:max_by), Hash.private_method_defined?(:max_by)

# a class under a builtin, one that includes the module, and Set
class Table < Hash; end
class Bag
  include Enumerable
  def each = yield(1)
end
p Table.method_defined?(:min_by), Table.private_method_defined?(:min_by), Table.method_defined?(:added)
p Bag.method_defined?(:min_by), Bag.private_method_defined?(:min_by)
p Set.method_defined?(:min_by), Set.private_method_defined?(:min_by)

p({a: 1}.respond_to?(:min_by), {a: 1}.respond_to?(:min_by, true))
p [1].respond_to?(:min_by), (1..2).respond_to?(:min_by), [1].respond_to?(:max_by)
p Table.new.respond_to?(:min_by), Bag.new.respond_to?(:min_by)

# the nearest word is the one that counts
class Hash; public :min_by; end
p Hash.method_defined?(:min_by), Table.method_defined?(:min_by), Array.method_defined?(:min_by)

# a later word of the module
module Enumerable; public :min_by; end
p Array.method_defined?(:min_by), Array.private_method_defined?(:min_by)
p Array.method_defined?(:map), Hash.private_method_defined?(:map)

module Comparable; private :clamp; end
p String.method_defined?(:clamp), Integer.private_method_defined?(:clamp)
class Numeric; private :step; end
p Integer.method_defined?(:step), Float.private_method_defined?(:step)
