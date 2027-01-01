# Object's own method, taken with instance_method before the class defines
# the name and bound to self with a splat of the new method's arguments,
# runs Object's, not the new method again
class Hand
  old = instance_method(:to_s)
  define_method(:to_s) { |*args| "<" + old.bind_call(self, *args)[0, 6] + ">" }
  same = instance_method(:==)
  define_method(:==) { |*args| [:==, same.bind_call(self, *args)] }
  define_method(:inspect) { |*args| Kernel.instance_method(:inspect).bind_call(self, *args)[0, 6] }
end
h = Hand.new
puts h.to_s, h.inspect
p h == h, h == Hand.new
begin
  h.to_s(1)
rescue ArgumentError => e
  puts e.message
end
begin
  h.==(1, 2)
rescue ArgumentError => e
  puts e.message
end

# in a loop over the names, below a class with a method of its own
class Base
  def to_s = "base"
end
class Loop < Base
  %i[to_s inspect].each do |n|
    old = instance_method(n)
    define_method(n) { |*args| "#{n}: " + old.bind_call(self, *args)[0, 6] }
  end
end
puts Loop.new.to_s, Loop.new.inspect

# in a class macro, on each name, a name the class defines ahead of it too
module Trace
  def trace(n)
    old = instance_method(n)
    define_method(n) do |*args|
      $log << n
      old.bind_call(self, *args)
    end
  end
end
class Macro
  extend Trace
  attr_accessor :hash
  def initialize
    @v = 3
    @hash = 7
  end
  trace :instance_variable_get
  trace :is_a?
  trace :hash
  trace :hash
end
$log = []
m = Macro.new
p m.instance_variable_get(:@v), m.is_a?(Macro), m.is_a?(String), m.hash
p $log
