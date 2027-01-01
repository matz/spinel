# main's Integer instance variable read in a method is nil where the method runs before its first write.
def inc = (@n += 1)
def orw = (@o ||= 7)
def andw = (@d && @d + 1)
def cmp = @c == nil
def arr = [@e, @e.nil?]
def str = "<#{@g}>"
def pass(x) = x
def set = (@c = 1; @d = 2; @e = 3; @g = 4; @h = 5)
p((inc rescue $!.class), orw, andw, cmp, arr, str, pass(@h), pass(@h).inspect)
def h = @h
h2 = h
p h2, h2.nil?, (h2 + 1 rescue $!.class)
[1].each { p @h }
l = -> { @h }
p l.call
set
p andw, cmp, arr, str, h, l.call
class X; def go(o) = o.send(:h); end
p X.new.go(self)
def pset(n) = (@pa = n)
def pg = @pa
def ph = @pf
def pseth = (@pf = 1.5)
px = pg
p px, pg.inspect, ph
pset(3); pseth
p pg, ph
def far(n) = (@far = n if n > 9)
far(5)
def farther = @far
p farther, farther.inspect
def mk(n)
  k = Class.new { def v = 1 }
  k.instance_variable_set(:@civ, n)
  [k.instance_variable_get(:@civ), @civ.inspect]
end
p mk(1), mk(2)
a = mk(3)
@count = 0
@total = 0
def add(n)
  @count += 1
  @total += n
end
def avg = @total / @count
10.times { |i| add(i) }
p avg, @count, @total
