# A class's own attr_* that takes a value from Kernel's rand, or puts a class
# in a local of its own, runs where the class body calls it.
class Dice
  def self.attr_reader(name, sides = 1)
    puts "reader #{name}"
    (@rolls ||= []) << rand(sides)
    super(name)
  end
  def self.rolls = @rolls
  attr_reader :a
  attr_reader :b, 1
  def initialize
    @a = 1
    @b = 2
  end
end
d = Dice.new
p d.a, d.b, Dice.rolls

class Typed
  def self.attr_accessor(name, type = Object)
    super(name)
    @given = type
    type = Integer
    (@used ||= []) << type
  end
  attr_accessor :a, String
  attr_accessor :b
  p @given, @used
end
t = Typed.new
t.a = 3
p t.a, t.b

class Plain
  def self.field(name)
    @order = rand(1)
    puts rand(1)
    attr_accessor name
  end
  def self.order = @order
  field :x
end
o = Plain.new
o.x = 5
p o.x, Plain.order
