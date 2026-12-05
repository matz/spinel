# A module method in two includers shares its nodes between the copies, so
# a write in it names one copy's local only: none of the copies' slots moves,
# and the push through the other includer's local still reaches its ivar.
module M
  def stash(a)
    @st = a
    k = a
    k << 1.0
    0
  end
  def st = @st
end
class A
  include M
end
class B
  include M
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def run = stash(@buf)
end
b = B.new
b.foreign(false)
b.run
p b.st
a = A.new
y = Array.new(1, 0.5)
a.stash(y)
p a.st, y
