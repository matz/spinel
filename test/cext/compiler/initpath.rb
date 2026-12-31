module Shop
  module Stock
    class Item; end
  end
end
class Item; end

require_relative "initpath"
p Shop::Stock::Item.value, Shop::Stock::Item.new.answer
p Item.respond_to?(:value)
