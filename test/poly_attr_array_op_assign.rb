# `b.a |= [2]` on an attr_accessor Array, where b is a local that may
# later hold an Integer: the Array's own operator, through the class the
# value is.
class Box
  attr_accessor :a
end
b = Box.new
b.a = [1]
b.a |= [2]
b.a += [3]
b.a -= [1]
b = 7 if ARGV.size > 99
p b.a
c = Box.new
c.a = %w[x]
c.a |= %w[y x]
c = 1 if ARGV.size > 99
p c.a
