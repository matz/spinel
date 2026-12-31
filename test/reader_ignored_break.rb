class M
  attr_reader :h
  def initialize(h) = @h = h
end
n = M.new({ "a" => "1" }).h { |*| break 9 }.dup
n["x"] = 1
p n["x"]

m = M.new({ "a" => "one" })
copy = m.h { break :unused }.clone
copy["b"] = 2
p copy["b"], m.h["b"]

class Item
  attr_reader :name
  def initialize(name) = @name = name
end
p Item.new("abc").name { break 7 }.upcase
class Yielder
  def name = yield
end
p Yielder.new.name { break 7 }
x = [Item.new("hello"), 3][ARGV.size]
p x.name { break 7 }
