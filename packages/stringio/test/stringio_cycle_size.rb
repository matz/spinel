# A cycle of a StringIO is sized by its bytes, as StringIO#size is.
require "stringio"
s = StringIO.new("ab\ncd\n")
p s.cycle.first(3)
p s.cycle.size, s.cycle(2).size
q = [s, 1][0]
p q.cycle.size, q.cycle(2).size
class Sub < StringIO; end
p Sub.new("abc").cycle(2).size
