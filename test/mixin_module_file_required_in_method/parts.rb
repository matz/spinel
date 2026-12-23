require_relative "shop"
module Shop
  module Labeled
    def label = "item"
  end
  module Kinds
    def kind = :part
  end
  module Priced
    def price = super + 1
  end
end
