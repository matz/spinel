# A def handed to a class method in a class body: it runs first, and the
# method gets its name.
class Calc
  def self.twice(name)
    define_method("#{name}_twice") { |x| send(name, x) * 2 }
  end
  twice def square(x) = x * x
  twice(def cube(x)
    x * x * x
  end)
end
p Calc.new.square_twice(4), Calc.new.cube_twice(2), Calc.new.square(3)

# more arguments, from a module the class extends
module Marks
  def mark(name, with: nil) = define_method("#{name}_mark") { with }
  def pair(a, b) = define_method("#{a}_#{b}") { [send(a), send(b)] }
end
class Api
  extend Marks
  mark def get(k) = k, with: :fetch
  pair def one = 1, def two = 2
  self.pair(:one, def three = 3)
end
p Api.new.get(1), Api.new.get_mark, Api.new.one_two, Api.new.one_three

# the hook runs before the call
class Hooked
  def self.method_added(name) = puts("added #{name}")
  def self.note(name) = puts("note #{name}")
  note def a = 1
  note def b = 2
end

# what the method answers goes on, and a def on self is one of these too
class Log
  @seen = []
  class << self
    attr_reader :seen
    def note(name, *tags) = (@seen << [name, *tags]; name)
  end
  note def a = 1
  note def b = 2, :x, :y
  private note def c = 3
  note(def self.d = 4)
  E = note def e = 5
end
p Log.seen, Log.new.respond_to?(:b), Log.new.respond_to?(:c), Log.d, Log::E
