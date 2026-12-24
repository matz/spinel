module Shop; class Item; end; end
class Shop::Item
  class << self
    ITM = 6
    def itm = ITM
  end
end
module Ext; def self.itm = ITM; end
begin; p Ext.itm; rescue NameError => e; puts "NE #{e.message}"; end
