# with socket loaded too, a splat that is no Array is converted once for the name and the arguments
require "socket"
class Args
  attr_reader :calls
  def initialize = @calls = 0
  def to_a
    @calls += 1
    [:first, @calls]
  end
end
x = Args.new
p [[10, 20].send(*x), x.calls]
y = Args.new
p [[10, 20].public_send(*y), y.calls]

class Box
  def initialize(m) = @m = m
  def call(r) = r.send(*@m)
end
p Box.new(:to_s).call(5), Box.new([:+, 2]).call(5), Box.new("succ").call(5)
[:upcase, [:center, 7, "*"]].each { |k| p "abc".send(*k) }
