# A read the load runs, of a name defined nowhere, calls the const_missing
# the class (or a superclass) has defined by then; before that it raises.
class Early
  begin
    A = NOPE
  rescue NameError => e
    p e.message
  end
  def self.const_missing(n) = "late:#{n}"
  B = NOPE
  p B, NOPE2
  [1].each { |i| p [i, NOPE3] }
end
class Kid < Early
  p NOPE4
end
module Shop
  class Item
  end
end
Goods = Shop::Item
class Goods
  def self.const_missing(n) = :"g_#{n}"
  LIM = NOPE5
end
p Shop::Item::LIM
