# Method#inspect of a Method taken from a boxed receiver renders the method
# the receiver's class answers (its class, owner, parameters and place),
# as a typed receiver's does, not the wrapper that calls it.
module Greet
  def hello(x, *r, k: 1, &b) = "h"
end
class Voice
  include Greet
  def speak(a, b = 2) = "d#{a}"
  attr_reader :tone
end
class Loud < Voice
end
# (the place without the directory the test runs from)
def show(m) = m.inspect.sub(/ \S*\/([^\/\s]+:\d+>)\z/, ' \1')
[Voice.new, Loud.new, 2.5].each do |d|
  next unless d.respond_to?(:speak)
  p show(d.method(:speak))
  p show(d.method(:hello))
  p show(d.method(:tone))
  p show(d.method(:speak).unbind)
end
d = Voice.new
d = 2.5 if ARGV.size > 99
m = d.method(:speak)
p show(m), m.to_s == m.inspect
puts show(m)
x = ["ab", 3][ARGV.size]
p show(x.method(:upcase))
puts show(x.method(:center))
