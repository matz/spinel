# `new` with keywords on a Class value leaves out the arm of a class whose
# parameters cannot hold the arguments (ctor_arm_incompat, #15031). Two arms
# it must keep: an object of a subclass passed to a parameter of its ancestor's
# class, which the layout passes upcast; and a call with more positionals than
# the method takes, whose arm raises CRuby's ArgumentError, not NoMethodError.
# (An initialize's arm reaches its own ArgumentError ahead of the filter, in
# words of its own: only its class is printed.)
class Item
  def label
    "item"
  end
end

class Gadget < Item
  def label
    "gadget"
  end
end

class Store; end

class Box
  #: (Item item, ?mode: Integer) -> void
  def initialize(item, mode: 0)
    @item = item
    @mode = mode
  end

  def label
    "box of #{@item.label} (#{@mode})"
  end
end

class Tag
  #: (String text, ?mode: Integer) -> String
  def self.new(text, mode: 0)
    "tag:" + text
  end
end

class Shelf
  #: (String name, ?mode: Integer) -> void
  def initialize(name, mode: 0)
    @name = name
  end
end

p Box.new(Item.new).label
p Tag.new("t")
p Shelf.new("s").class

box = Object.const_get(ARGV[0] || "Box")
p box.new(Gadget.new, mode: 1).label

tag = Object.const_get(ARGV[1] || "Tag")
begin
  tag.new(Store.new, 1, mode: 0)
rescue ArgumentError => e
  puts "Tag: #{e.message}"
end

shelf = Object.const_get(ARGV[2] || "Shelf")
begin
  shelf.new(Store.new, 1, mode: 0)
rescue ArgumentError => e
  puts "Shelf: #{e.class}"
end
