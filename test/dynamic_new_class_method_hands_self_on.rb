# What a class method does with its own class can still hand it to an unknown
# `@k.new(v)`: each initialize takes the String.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
def give(k, v) = Maker.new(k).make(v).n
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Me < Item
  def self.me = self
end
class Stored < Item
  def self.put = @@k = self
  def self.got = @@k
end
class Passed < Item
  def self.pass = give(self, "passed")
end
class Yielded < Item
  def self.each = yield(self)
end
class Bound < Item
  def self.block = [1].map { self }
end
class Local < Item
  def self.held
    k = self
    k
  end
end
class Named < Item
  def Named.me = self
end
class Shovel < Item
  class << self
    def me = self
  end
end
class Top < Item
  def self.top = hand(self)
end
def hand(k) = give(k, "top")
class Parent < Item
  def self.me = self
end
class Child < Parent
end
p Item.new(1).n + Me.new(2).n
p give(Me.me, "me")
Stored.put
p give(Stored.got, "stored")
p Passed.pass
Yielded.each { |k| p give(k, "yielded") }
p give(Bound.block[0], "bound")
p give(Local.held, "local")
p give(Named.me, "named")
p give(Shovel.me, "shovel")
p Top.top
p give(Child.me, "child")
