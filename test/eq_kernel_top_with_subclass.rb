# spinel: share
# A later Kernel#== (reading self) or Object#remove_method :== exposing
# Kernel#== must still be reached on a class whose subclass defines ==, with
# the receiver (not main) passed as self.

class Base
  def tag = 7
end
class Sub < Base
  def ==(o) = super
end
class SubOwn < Base
  def ==(o) = o == 4
end

a = Base.new
b = Sub.new
c = SubOwn.new
p [a == 7, a == a, [a].include?(7), [a, 1][0] == 7, b == 7, c == 4]

module Kernel
  def ==(o) = self.is_a?(Base) && o == 7
end

p [a == 7, a != 7, a === 7, [a].include?(7), [a, 1][0] == 7, b == 7, c == 4, c == 7]

class Object
  def ==(o) = o == 8
end
p [a == 7, a == 8, [a, 1][0] == 8]

class Object
  remove_method :==
end
p [a == 7, a == 8, [a, 1][0] == 7, [a, 1][0] == 8]
