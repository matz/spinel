# A constant a statement under a condition gives a class to (`CX = Leaf if
# ...`) is unset where the statement did not run: a call on it raises
# NameError, though the class it would name is known.
class Leaf
  def v = 1
  def self.k = 7
  def self.each_two; yield 1; yield 2; end
end
module Holder; CX = Leaf if ARGV.size > 5; SET = Leaf if ARGV.size == 0; end
CY = Leaf if ARGV.size > 5
CZ = Leaf if ARGV.size == 0
class User; include Holder; end

def t
  yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
def twice(a) = a * 2

t { p Holder::CX.new.v }
t { p Holder::CX.k }
t { p CY.new.v }
t { p CY.k }
t { p CY.name }
t { o = Holder::CX.new; p o.v }
t { p twice(CY.k) }
t { CY.each_two { |x| p x } }
t { p User::CX.new.v }
t { p [1, CY.k] }
t { x = CY.k + 1; p x }
p (User::CX.new.v rescue 0)
p (CY.k rescue 0)
# set ones answer
p Holder::SET.new.v, Holder::SET.k, CZ.new.v, CZ.k, User::SET.k, twice(CZ.k)
CZ.each_two { |x| p x }
p (CZ.k rescue 0)
