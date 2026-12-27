# The alias keeps the builtin map, which a later def of map in the module replaces for a class that includes it.
module Enumerable
  alias keep_map map
end
module Enumerable
  def map = :mine
end
class Bag
  include Enumerable
  def each = yield(1)
end
class SubArray < Array; end
p [1, 2].keep_map { |x| x + 1 }
p [1, 2].map { |x| x + 2 }
p SubArray[1, 2, 3].keep_map { |x| x }.keep_map { |x| [x] }.size
p Bag.new.map
