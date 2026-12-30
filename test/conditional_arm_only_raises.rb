# A call written out once per class it may reach is a conditional whose arms for
# the other classes only raise: beside an Array they answer its nil.
class Ring
  include Enumerable
  def initialize = @a = [3, 1]
  def each(&b) = @a.each(&b)
end
class Holder
  attr_reader :ring
  def initialize = reset
  def reset = @ring ||= Ring.new
end
p Holder.new.ring.select { |x| x > 1 }.sort
class Input
  attr_writer :input
  def read = @input.raw(intr: false) { 1 }
end
module Words
  class << self
    def dict = @dict ||= load
    def load = Set.new(["zz", "a", "bcd"])
    def reset! = @dict = nil
  end
end
def a1 = Words.dict.select { |w| w.size > 1 }.sort
def a2 = Words.dict.reject { |w| w.size > 1 }.to_a
def a3 = Words.dict.map { |w| w.size }.sort
def a4 = Words.dict.sort_by { |w| -w.size }.first
def a5 = Words.dict.select { |w| w.size > 1 }.size
p a1, a2, a3, a4, a5
Words.reset!
p a1
