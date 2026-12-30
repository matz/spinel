# `alias [] new` in class << self, called on the class of an instance
class Item
  attr_reader :parts
  class << self
    alias [] new
    def made = @made ||= []
    alias make new
  end

  def initialize(*parts, unit: nil, &block)
    @parts = parts
    @parts += [unit] if unit
    @parts += [block.call] if block
    self.class.made << @parts.size
  end

  def |(other) = self.class[*(parts | other.parts)]
  def again(unit) = self.class.make(*parts, unit: unit) { :last }
end

a = Item[1, 2]
b = Item.make(2, 3)
p (a | b).parts
p a.again(:kg).parts
p Item.made
p a.class[5].parts

# another class with a new of its own
class Reader
  attr_reader :mode
  def self.new(mode) = allocate.tap { |r| r.set(mode) }
  def set(mode) = @mode = mode
end
p Reader.new(:plain).mode
