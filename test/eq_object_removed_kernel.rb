# spinel: share
# Removing Object#== while Kernel#== stays defined must not recurse or
# compare against main's self on a boxed plain object.

module Kernel
  def ==(o) = equal?(o)
end
class Plain; end
x = [Plain.new, 1][0]
p x == 1, x == x
class Object
  def ==(o) = equal?(o)
end
p x == 2, x == x
class Object
  remove_method :==
end
p x == 3, x == x
