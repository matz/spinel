# An index store on a slot that may hold another type, where the index
# rebinds the slot: the store lands in the Array read first, and the slot
# keeps the new value.
class S
  def initialize = @d = [1, 2]
  def sw(i) = (@d = [7, 8]; i)
  def put
    old = @d
    @d[sw(0)] = 0
    p old, @d
  end
  def put_widen
    old = @d
    @d[sw(1)] = "s"
    p old, @d
  end
  def put_same
    @d[(@d[0] += 1; 0)] = "t"
    p @d
  end
  def x = (@d = S.new)
  def str = (@d = "abc")
end
S.new.x if ARGV.size > 99
S.new.str if ARGV.size > 99
S.new.put
S.new.put_widen
S.new.put_same
def loc
  a = [1, 2]
  a = "q" if ARGV.size > 99
  b = a
  a[(a = [5]; 0)] = :z
  p a, b
  c = [1, 2]
  c = {} if ARGV.size > 99
  c[(c[1] = 9; 0)] = 3.5
  p c
end
loc
