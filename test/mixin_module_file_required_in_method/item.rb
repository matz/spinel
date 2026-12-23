require_relative "parts"
module Shop
  class Item
    include Labeled
    extend Kinds
    prepend Priced
    def price = 10
  end
end
