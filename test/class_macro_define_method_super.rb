# A class method that defines a method whose block calls super() with the
# method's parameter, called in subclass bodies.

# the macro has the name of the instance method it defines
class Base
  def self.opt(o)
    define_method(:opt) { super() + [o] }
  end
  def opt = [0]
end
class One < Base
  opt 1
end
class Two < One
  opt 2
end
class Plain < Two
end
p Base.new.opt, One.new.opt, Two.new.opt, Plain.new.opt

# a name of its own
class Shape
  def self.tagged(t)
    define_method(:tags) { super() + [t] }
  end
  def tags = ["shape"]
end
class Round < Shape
  tagged :round
end
class Circle < Round
  tagged "circle"
end
p Shape.new.tags, Round.new.tags, Circle.new.tags

# the method is called on self only
class Job
  attr_reader :all
  def self.step(s)
    define_method(:step) { super() + s }
  end
  def step = 1
  def initialize = @all = step
end
class Long < Job
  step 10
end
class Longer < Long
  step 100
end
p Job.new.all, Long.new.all, Longer.new.all

# a class method's own super still reaches the superclass's
class Maker
  def self.build(n) = "maker #{n}"
end
class Sub < Maker
  def self.build(n) = super + "!"
end
p Sub.build(3)

# so does one a module gives the class
module Loud
  def make(n) = super.upcase
end
class Source
  def self.make(n) = "made #{n}"
end
class Derived < Source
  extend Loud
end
p Derived.make(4)
