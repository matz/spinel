# A constant written in a class reopened through a constant that names
# it is the class's: its path through the class's own name reads it.
module Shop
  class Item
  end
end
Goods = Shop::Item
class Goods
  LIMIT = 3
  def limit = LIMIT
end
p Goods::LIMIT
p Shop::Item::LIMIT
p Shop::Item.new.limit
p defined?(Shop::Item::LIMIT)
p Shop::Item.const_get(:LIMIT)
