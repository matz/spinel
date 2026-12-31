# Entries that take and answer numbers let no class in: Item is not made by the
# `new` on an unpinned class, and keeps its Integer.
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Text
  def initialize(s) = @s = s
  def size = @s.size
end
class Other
  def initialize(a) = @a = a
end
module ExtClassScalarEntry
  def self.make(k, v) = k.new(v)
  def self.look(n) = Object.const_get("Oth" + n).name
  #: (Integer) -> Integer
  def self.run(a) = Item.new(a).n + make([Text, nil].first, "ab").size
end
