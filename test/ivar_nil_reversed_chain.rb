# A nil that moves down a chain of ivars written in reverse order is found one
# ivar per round of the analysis. The program has more ivars than methods and
# locals, so the rounds allowed must count the ivars. The nil starts in the
# child, the chain is the parent's.
class Shift
  def initialize
    @a = 1
    @b = 2
    @c = 3
    @d = 4
    @e = 5
    @f = 6
    @g = 7
    @h = 8
    @i = 9
    @j = 10
    @k = 11
    @l = 12
    @m = 13
    @n = 14
    @o = 15
    @p = 16
  end

  def step
    @p = @o
    @o = @n
    @n = @m
    @m = @l
    @l = @k
    @k = @j
    @j = @i
    @i = @h
    @h = @g
    @g = @f
    @f = @e
    @e = @d
    @d = @c
    @c = @b
    @b = @a
  end

  def last
    @p
  end
end

class Clearing < Shift
  def clear
    @a = nil
  end
end

s = Clearing.new
p s.last
s.clear
14.times { s.step }
p s.last
s.step
p s.last
