# The value of a yield as an argument of another yield, where the blocks of
# the calls answer values of different classes.

def twice = yield(yield(1))
p twice { |x| x * 3 }
p twice { |x| [x] }
p twice { |x| x.to_s }
p twice { |x| x.nil? ? :none : nil }

def chosen(c) = yield(c ? yield(1) : 2.5)
p chosen(true) { |x| x + 1 }
p chosen(true) { |x| [x, x] }
p chosen(false) { |x| x.to_s }

def second(v) = yield(v, yield(v, 0))
p second(2) { |a, b| a + b }
p second("s") { |a, b| [a, b] }

class Box
  def twice = yield(yield(1))
end
p Box.new.twice { |x| x + 2 }
p Box.new.twice { |x| [x] }

class Object
  def thrice = yield(yield(yield(1)))
end
p 5.thrice { |x| x * 3 }, "s".thrice { |x| [x] }, nil.thrice { |x| x.to_s + "a" }
