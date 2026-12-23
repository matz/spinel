class Leaf
  def self.who = "top"
end
module Widget; end
Holder = [Widget].first
class Holder::Leaf
  def self.who = "widget"
end
p Leaf.who
p Holder::Leaf.who
p Leaf.equal?(Holder::Leaf)
