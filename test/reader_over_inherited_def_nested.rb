# An attr_reader in a begin, a parenthesized group or a conditional's
# arm of a subclass body stands over the superclass's def of the name:
# a call from a superclass method on a subclass instance reaches it.
class Item
  def label = "Item"
  def show = label
end
class Crate < Item
  begin attr_reader :label end
  def initialize(label) = @label = label
end
class Box < Item
  (attr_reader :label)
  def initialize(label) = @label = label
end
class Bag < Item
  attr_reader :label if ARGV.size > 5
  def initialize(label) = @label = label
end
class Tin < Item
  if ARGV.size > 3 then 1 elsif ARGV.empty? then attr_reader :label end
  def initialize(label) = @label = label
end
p Crate.new("crate").label, Crate.new("c").show
p Box.new("b").show, Bag.new("g").show, Tin.new("t").show
p Bag.instance_methods(false).sort, Tin.instance_methods(false).sort
