# `alias` of an operator class method in a method body, where a later `class << K` redefines it
class Row
  def self.[](n) = "old #{n}"
  def self.+(n) = "plus #{n}"
  def self.install
    class << self
      alias saved []
      alias_method :added, :+
    end
  end
end
Row.install
p [Row.saved(1), Row[1], Row.added(1), Row + 1]
class << Row
  def [](n)
    "new #{n}"
  end
  def +(n) = "new plus #{n}"
end
p [Row.saved(1), Row[1], Row.added(1), Row + 1]
Row.install
p [Row.saved(1), Row[1], Row.added(1), Row + 1]

# redefined in `class << self` of a reopening, with super
class Base
  def self.<<(n) = "base #{n}"
end
class Leaf < Base
  def self.<<(n) = "leaf " + super
  def self.keep
    class << self
      alias push <<
    end
  end
end
Leaf.keep
p [Leaf.push(1), Leaf << 1]
class Leaf
  class << self
    def <<(n) = "leaf2 " + super
  end
end
p [Leaf.push(1), Leaf << 1]
Leaf.keep
p [Leaf.push(1), Leaf << 1]
