# A class method that takes a method of its class by its argument, and defines
# another in its place.
class Calc
  def self.memo(name)
    orig = instance_method(name)
    cache = {}
    define_method(name) { |*a| cache.key?(a) ? cache[a] : (cache[a] = orig.bind_call(self, *a)) }
  end

  def self.plus(name, n)
    orig = instance_method(name)
    define_method(name) { |x| orig.bind_call(self, x) + n }
  end

  attr_reader :runs

  def initialize = @runs = 0
  def square(x) = (@runs += 1; x * x)
  def cube(x) = (@runs += 1; x * x * x)
  def half(x) = x / 2
  memo :square
  memo :cube
  plus :half, 1
  plus :half, 10
end
c = Calc.new
p c.square(4), c.square(4), c.square(5), c.runs
p c.cube(4), c.cube(4), c.runs
p c.half(8)

# in a module the class extends, with a name it computes and other reads
module Logged
  def logged(base)
    name = "do_#{base}"
    body = instance_method(name)
    puts "#{name}/#{body.arity}"
    define_method(name) { |*a| "[#{name} #{body.bind_call(self, *a)}]" }
  end
end
class Job
  extend Logged
  def do_run(x, y) = x + y
  def do_stop = :stopped
  logged :run
  logged :stop
end
p Job.new.do_run(1, 2), Job.new.do_stop

# a subclass's super reaches the new one; a method of the superclass is taken
class SubJob < Job
  def do_stop = super + "!"
  logged :run
end
p SubJob.new.do_stop, SubJob.new.do_run(3, 4), Job.new.do_run(3, 4)

# the method held by a second local, and by one of a conditional's arms
class Copied
  def self.wrap(n)
    first = instance_method(n)
    second = first
    third = (n == :foo ? second : first)
    define_method(n) { third.bind_call(self) + second.bind_call(self) }
  end
  def foo = 1
  def bar = 2
  wrap :foo
  wrap :bar
end
p Copied.new.foo, Copied.new.bar
