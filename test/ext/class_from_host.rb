# A class the host takes off an object and passes to an entry: no code of the
# library hands it to the `new`.
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Other; end
module ExtClassFromHost
  #: () -> untyped
  def self.sample = [Item.new(3), 1].first
  #: (untyped, untyped) -> untyped
  def self.build(k, v) = k.new(v)
  def self.look = Object.const_get("Oth" + "er").name
end
