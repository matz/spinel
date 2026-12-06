# A header written as a path whose namespace is a constant holding a value
# the compiler does not follow (`Holder = [Widget].first`) opens a class of
# its own: it is not the class of another namespace that shares the leaf.
module Other
  class Leaf
    def self.label = "other"
    def hi = "other hi"
  end
  module Tool
    def self.label = "other tool"
  end
end
module Widget; end
Holder = [Widget].first

module Holder::Leaf
  def self.label = "widget"
end
class Holder::Tool
  def self.label = "widget tool"
  def hi = "widget tool hi"
end
# the same header again reopens the one it made
module Holder::Leaf
  def self.more = "more"
end
class Holder::Leaf::Deep
  def hi = "deep"
end

p Other::Leaf.label
p Other::Leaf.new.hi
p Other::Tool.label
p Holder::Leaf.label
p Holder::Leaf.more
p Holder::Leaf::Deep.new.hi
p Holder::Tool.label
p Holder::Tool.new.hi
p Other::Leaf.respond_to?(:more)
p Holder::Leaf.respond_to?(:more)
p Other::Leaf.equal?(Holder::Leaf)

# the header before the other namespace's class
Holder2 = [Widget].last
module Holder2::Late
  def self.label = "widget late"
end
module Other
  class Late
    def self.label = "other late"
  end
end
p Holder2::Late.label
p Other::Late.label
