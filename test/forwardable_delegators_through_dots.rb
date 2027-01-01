# A call that hands `...` on to a delegator gives it the keywords and the
# block that came. And whether keywords came is not asked of a Hash#empty?
# the program defines.
require 'forwardable'
class Hash
  def empty? = true
end
class Core
  def read(a = nil, prompt: 'none') = [a, prompt]
  def walk(a) = block_given? ? yield(a) : :none
  def named(a, k: 0) = [a, k]
end
class Line
  extend Forwardable
  def_delegators :@core, :read, :walk, :named
  def initialize = @core = Core.new
end
class Wrap
  def initialize = @line = Line.new
  def ask(...) = @line.read(...)
  def go(...) = @line.walk(...)
end
w = Wrap.new
p w.ask('x', prompt: 1), w.ask(prompt: 2), w.ask('y'), w.ask
p w.go(1) { |x| x + 1 }, w.go(1)
p Line.new.named(1, k: 2), Line.new.named(3)
