# A class reopened through a constant that names it (`Goods = Shop::Item;
# class Goods`) defines its constants in that class: a bare read from an
# unrelated class does not find them, and the body reads them as the class's.
module Shop
  TAX = 10
  class Item
    BASE = 1
  end
  module Helpers
    HELP = :help
  end
end
Goods = Shop::Item
Hl = Shop::Helpers
class Goods
  LIMIT = 3
  include Hl
  def limit = LIMIT
  def base = BASE
  def help = HELP
  def tax = defined?(TAX).inspect
  class Inner
    def lim = defined?(LIMIT).inspect
  end
end
module Hl
  EXTRA = :extra
end
class Other
  def self.l = defined?(LIMIT).inspect
  def self.e = defined?(EXTRA).inspect
end
i = Shop::Item.new
p i.limit, i.base, i.help, i.tax
p Goods::Inner.new.lim, Shop::Item::Inner.new.lim
p Goods::LIMIT, Hl::EXTRA
p Other.l, Other.e
begin
  Other.class_eval { p LIMIT }
rescue NameError => e
  puts e.message
end
