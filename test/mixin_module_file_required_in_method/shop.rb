module Shop
  def self.item
    require_relative "item"
    Item.new
  end
end
