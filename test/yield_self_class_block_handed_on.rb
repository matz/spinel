# A class method that hands its block on to a second yielding method, called on
# self.class or on a class body's self: each call answers its own block's value.
module Keep
  def self.with
    yield
  end

  def self.pass(x)
    yield x
  end
end

class Shop
  def self.off = Keep.with { yield }
  def self.over(n) = Keep.pass(n) { |v| yield v, n }

  p self.off { true }
  p(self.off { 1.5 })

  def save = true
  def save_off = self.class.off { save }
  def text = self.class.off { "text" }
  def nothing = self.class.off { nil }
  def maybe(x) = self.class.off { next 1 if x; nil }
  def twice = self.class.over(2) { |v, n| v * n }
  def join = self.class.over("s") { |v, n| v + n }
end

shop = Shop.new
p shop.save_off
p Shop.off { shop }.save
p shop.text.upcase, shop.nothing, shop.maybe(true), shop.maybe(false)
p shop.twice, shop.join
p Shop.over(:k) { |v, n| [v, n] }

# through extend, and only from self.class
module Off
  def off = Keep.with { yield }
end

class Desk
  extend Off
  def eight = self.class.off { 8 }
end
p Desk.new.eight
p Desk.off { "four" }.size

class Lamp
  def self.off = Keep.with { yield }
  def a = self.class.off { :a }
  def b = self.class.off { [2.5] }
end
p Lamp.new.a, Lamp.new.b
