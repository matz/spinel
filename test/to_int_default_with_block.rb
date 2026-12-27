# A #to_int whose optional parameter's default holds a block or a lambda
# with locals of its own is called by an implicit conversion of a value
# known only at run time, as one with a plain default is.
def y(v) = yield(v)
class Tp
  def to_int(pr = -> { y(/a/) { |v| v } =~ "a"; -> { $~[0] } })
    1
  end
end
class Tq
  def to_int(a = 2, pr = -> { [a].map { |w| w + a } })
    pr.call[0]
  end
end
p Integer([y(Tp.new) { |v| v }, 1][0])
p Integer([Tq.new, 1][0])
p [10, 20, 30, 40, 50][[Tq.new, 1][0]]
