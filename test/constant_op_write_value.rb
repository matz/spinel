# `&&=`, `||=` and `+=` on a constant, read as a value.
module M
  ON = 3
  OFF = false
  LIST = [1]
  module Inner
    NAME = "a"
  end
  p((OFF ||= :first))
end
TOP = 2
ZERO = nil

x = (M::ON &&= 5)
p x, M::ON
p((M::Inner::NAME += "b"), M::Inner::NAME)
p((M::NEW ||= "made"), M::NEW)
p((M::LIST ||= 1), (M::LIST &&= [2, 3]))
p((ZERO &&= 1), (TOP &&= "two"), TOP)
p [1].map { M::ON += 1 }

def last(n) = (M::ON += n)
p last(10)
def go
  return (M::ON &&= nil)
end
p go, M::ON
p [1, 2].map { |i| M::MEMO ||= i }

if (M::ON ||= false) then puts "on" else puts "off" end
puts "unless" unless (M::ON &&= 1)
COUNT = 1
puts "count #{COUNT}" if (COUNT += 1)
a = b = (M::Inner::NAME &&= :c)
p a, b
p defined?(M::ON &&= 1), M::ON
p((::TOP &&= 4) + 1)

# a constant of the class itself, beside one of the same name elsewhere
class Base; STEP = 1; end
class Own < Base
  STEP = 2
  p((STEP &&= 3))
end
p((Own::STEP ||= 9), Base::STEP)
module Outer
  LIMIT = 7
  module In; LIMIT = 8; end
  p((In::LIMIT &&= 10), LIMIT)
end
