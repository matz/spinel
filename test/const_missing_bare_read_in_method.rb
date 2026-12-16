# A bare read in a method of a name defined nowhere calls the const_missing
# of the class it is read in (or of a superclass), with that class as self,
# also in a class reopened through a constant that names it.
class Base
  def self.const_missing(n)
    n == :KNOWN ? [self, n] : raise(NameError, "no #{n}")
  end
  def known = KNOWN
  def other = OTHER
end
class Sub < Base
  def known = KNOWN
  def self.cls_known = KNOWN
end
module Cfg
  def self.const_missing(n) = "cfg:#{n}"
  def self.get = SETTING
end
p Base.new.known
p Sub.new.known
p Sub.cls_known
p Cfg.get
begin
  Base.new.other
rescue NameError => e
  p e.message, e.name
end
module Shop
  class Item
    def self.const_missing(n) = :"item_#{n.downcase}"
  end
end
Goods = Shop::Item
class Goods
  LIMIT = 3
  def lim = [LIMIT, NOPE]
end
p Shop::Item.new.lim
