# A `when *LIST` the compiler reaches before any other read of LIST, in a
# program whose class body also expands `attr_reader *NAMES`: counting the
# `when` read must not write to the table it may just have grown (the
# compiler crashed here).
LIST = [1, 2]

def pick(x)
  case x
  when *LIST then :in
  else :out
  end
end

class Box
  NAMES = %i[a b]
  attr_reader *NAMES
  def initialize = (@a, @b = 1, 2)
end

p pick(1), pick(3)
box = Box.new
p box.a, box.b
