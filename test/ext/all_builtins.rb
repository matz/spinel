# --ext-class all on a program whose calls splice builtins/ files: their
# modules are the compiler's, and get no forwarders. A forwarder in
# Enumerable made it the program's reopening, and the flat_map of an Array
# found no method.
class Bag
  include Enumerable
  def initialize = @a = [3, 1, 2]
  def each(&b) = @a.each(&b)
end
p [[1], [2]].flat_map { |x| x }
p Bag.new.sort, Bag.new.flat_map { |x| [x, x] }
