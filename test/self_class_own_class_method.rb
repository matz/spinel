# `self.class` where the program has a method `class` of its own: `new` and
# `allocate` are sent to what that method answers, not to the receiver's class.
class Part
  attr_reader :v
  def initialize = @v = 7
end

class Whole
  def class = Part
  def another = self.class.new
  def blank = self.class.allocate
end

class Half < Whole; end

[Whole.new, Half.new].each { |x|
  p x.another.instance_of?(Part), x.another.v, x.blank.instance_of?(Part), x.blank.v
}

# only a subclass has one
class Shape
  def another = self.class.new
  def blank = self.class.allocate
end

class Proxy < Shape
  def class = Part
end

p Shape.new.another.instance_of?(Shape), Shape.new.blank.instance_of?(Shape)
p Proxy.new.another.instance_of?(Part), Proxy.new.blank.instance_of?(Part)

# a class with no subclass, and a method `class` that calls super
class Lone
  def class = Part
  def blank = self.class.allocate
  def another = self.class.new
end
p Lone.new.blank.instance_of?(Part), Lone.new.another.v

class Seen
  attr_reader :asked
  def class
    @asked = true
    super
  end
  def blank = self.class.allocate
end
s = Seen.new
p s.blank.instance_of?(Seen), s.asked

# an `allocate` of the answered class
class Made
  def self.allocate = :made
end
class Maker
  def class = Made
  def blank = self.class.allocate
end
class SubMaker < Maker; end
p Maker.new.blank, SubMaker.new.blank
