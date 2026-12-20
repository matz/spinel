module Shop
  TAX = 10
  module Helpers
    include Shop if ARGV.size > 99
  end
end
class Goods
  include Shop::Helpers
  def tax = defined?(TAX).inspect
  def tax2 = TAX
end
p Goods.new.tax
p((Goods.new.tax2 rescue $!.class))
p Goods.include?(Shop)
p((Goods::TAX rescue $!.class))
p defined?(Goods::TAX)

module Store
  RATE = 3
  module Helpers
    include Store if ARGV.empty?
  end
end
class Item
  include Store::Helpers
  def rate = defined?(RATE).inspect
  def rate2 = RATE
end
p Item.new.rate
p Item.new.rate2
p Item::RATE
p defined?(Item::RATE)

module Deep
  LEVEL = 7
  module A
    while ARGV.size > 99 do include Deep; break end
  end
  module B
    include A
  end
end
class Leaf
  include Deep::B
  def level = (LEVEL rescue $!.class)
end
p Leaf.new.level
