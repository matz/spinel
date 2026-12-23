# A bare call in a module's method reaches a top-level def that Object also
# has from a mixin included after it: the def's own function takes no self.
module Inner
  def greet = kept
  def greet_with(n) = kept_sum(n, 2)
  def greet_block = kept_block { |x| x * 3 }
end
include Inner

begin
  greet
rescue NameError => e
  p e.class
end

module Tail
  def kept = 1
  def kept_sum(a, b = 10) = a - b
  def kept_block = yield(1)
end

def kept = 2
def kept_sum(a, b = 10) = a + b
def kept_block = yield(4)
include Tail

p greet
p greet_with(5)
p greet_block

class Holder
  def run = [greet, greet_with(1)]
end
p Holder.new.run
