# Two calls with an argument and a block through a Delegator and through a
# method_missing forwarder reach the target's each_slice, each_cons and inject.
require "delegate"

class Fwd
  def initialize(o) = @o = o
  def method_missing(m, *args, &block) = @o.__send__(m, *args, &block)
  def respond_to_missing?(m, priv = false) = true
end

[SimpleDelegator, Fwd].each do |k|
  w = k.new([1, 2, 3])
  p w.each_slice(2) { |s| p s }.class
  p w.each_cons(2) { |s| p s }.class
  p w.inject(10) { |a, b| a + b }
  h = k.new({ a: 1, b: 2 })
  p h.each_slice(1) { |s| p s }.class
  p h.inject(0) { |a, (_, v)| a + v }
  r = k.new(1..4)
  p r.each_slice(3) { |s| p s }.class
  p r.each_cons(3) { |s| p s }.class
end
