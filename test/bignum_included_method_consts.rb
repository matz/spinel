# A method a module brings into Integer, which reads constants, answers on a Bignum as on a machine Integer

LIMIT = 2**64

module Words
  PREFIX = "n:"
  def words = Words.format(self)
  def self.format(n) = "<#{n}>"
  def tagged = PREFIX + Words.format(self) + Math.sqrt(4).to_s
  def big? = self > LIMIT
  def pad(a = 1, *r, k: 2) = [self, a, r, k, Helper.new(self).twice]
  def digits_each = to_s.each_char { |c| yield c.to_i }
end

class Helper
  def initialize(n) = @n = n
  def twice = @n * 2
end

class Integer
  include Words
  def own = Helper.new(self).twice
end

p [5, 10**30].map(&:words)
[5, 10**30].each do |n|
  p n.words, n.tagged, n.big?, n.own, n.pad, n.pad(3, 4, k: 5)
  p n.send(:words), n.public_send(:own), n.__send__("pad", 7), n.respond_to?(:words)
  s = 0
  n.digits_each { |d| s += d }
  p s
end
x = 10**30
p x.words, x.send(:words)

# a constant of the module's own beside one of the top level
module Deep
  FLOOR = 3
  def over = [FLOOR, LIMIT]
end
class Integer
  include Deep
end
p [5, 10**30].map(&:over)

# a class or a module written in the module is a constant of it, and one that has the module's own name too
module Nest
  module Inner; Z = 4; end
  Made = Struct.new(:v)
  def nest_read = Inner::Z + self
  def nest_made = Made.new(self).v
end
module Same
  class Same; def self.wrap(x) = [:in, x]; end
  def same_wrap = Same.wrap(self)
end
class Integer
  include Nest
  include Same
end
[10**30, 5].each { |n| p n.nest_read, n.nest_made, n.same_wrap }
