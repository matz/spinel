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

# A copy of a Hash or a String that no local holds: the C asks the value's
# class of its box, and read a constant or an instance variable without one.
General = { "a" => 1, :b => "x" }
Other = General.dup.update(c: 2)
$pairs = { "g" => 1, 2 => nil }
class Meta
  @@list = [1, "x", nil]
  def initialize(name) = (@name = name; @env = { 1 => "a", "z" => nil }; @text = String.new("ab") << "c")
  def copies = [@name.dup, @env.dup, @env.clone, @text.dup, @@list.dup, $pairs.dup]
end
p Other, General.size, Meta.new("GET").copies
