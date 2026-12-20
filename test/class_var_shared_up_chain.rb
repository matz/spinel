# A class variable written in a class and again below it, or in a module
# and again in the class that includes it, is one variable: no overtaking

class Base
  @@count = 1
  def self.count = @@count
end
class Child < Base
  @@count = 2
  def bump = @@count += 1
end
p Base.count, Child.new.bump, Base.count

module Tagged
  @@tag = "m"
  def tag = @@tag
end
class Item
  include Tagged
  @@tag = "c"
  def own = @@tag
end
p Item.new.tag, Item.new.own
