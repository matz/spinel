# A class a lambda's body opens in a module, reopened at the top level through
# its path or a constant that names it, holds the reopening's constants.
-> { module Shop
  class Item
  end
end }.call
Goods = Shop::Item
class Goods
  LIMIT = 3
end
p Goods::LIMIT
p Shop::Item::LIMIT
class Shop::Item
  SIZE = 5
end
p Shop::Item::SIZE
p Goods::SIZE
p Goods.equal?(Shop::Item)
