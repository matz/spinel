# self.new in a class body, as written or as a class macro's const_set leaves it, makes an object of the class
class Color
  attr_reader :name, :level
  def initialize(name = :none, level = 0) = (@name, @level = name, level)
  WHITE = self.new(:white)
  LIST = [self.new(:a, 1), new(:b, 2)]
  EACH = [3, 4].map { |n| self.new(:n, n) }
  @default = self.new
  class << self
    attr_reader :default
    def value(name, level) = const_set(name.to_s.upcase, new(name, level))
    def pair(a, b)
      const_set(:PAIR, [new(a), self.new(b)])
    end
  end
  value :red, 1
  value :blue, 2
  pair :x, :y
  puts self.new(:printed).name
end
class Shade < Color
  DARK = self.new(:dark)
  value :green, 3
end
p Color::WHITE.name, Color::LIST.map(&:level), Color::EACH.map(&:level), Color.default.name
p Color::RED.name, Color::BLUE.level, Color::PAIR.map(&:name)
p Shade::DARK.class, Shade::GREEN.class, Shade::GREEN.level

# with a method made beside the constant
class State
  attr_reader :name
  def initialize(name) = @name = name
  def self.state(name)
    const_set(name.to_s.upcase, new(name))
    define_method("#{name}?") { self.name == name }
  end
  state :idle
  state :busy
end
p State::IDLE.idle?, State::IDLE.busy?, State::BUSY.busy?

# a Struct
class Point < Struct.new(:x)
  ORIGIN = self.new(0)
end
p Point::ORIGIN
