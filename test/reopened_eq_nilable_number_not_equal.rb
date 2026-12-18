# `x != v` on an Integer or Float that may be nil, where the program gives
# the class an ==: BasicObject#!= negates that ==, and nil's own == answers
# for a nil.
class Float
  def ==(o) = o.is_a?(Float) && (self - o).abs < 0.5
end
class Integer
  def ==(o) = o.is_a?(Integer) && (self % 10).equal?(o % 10)
end

x = 1.5
x = nil if ARGV.size > 99
p x != 1.7
p x != 2.5
p x == 1.7
p 1.7 != x

y = 13
y = nil if ARGV.size > 99
p y != 3
p y != 4
p 23 != y

z = nil
z = 2.0 if ARGV.size > 99
p z != 2.0
p z != nil
