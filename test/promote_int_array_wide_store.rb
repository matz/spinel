# Under --int-overflow=promote, an Integer past the word stored into an Array
# built of small Integers is kept, whichever way the Array is built and the
# value stored, and every other name of the Array sees it. Each store raised
# TypeError, "cannot store Integer into an Array[Integer]".
def wide(v) = v << 70

class Slots
  def initialize(kind)
    @v = case kind
         when 0 then [0, 0]
         when 1 then [0] * 2
         when 2 then Array.new(2, 0)
         else Array.new(2) { 0 }
         end
  end

  def []=(i, x)
    @v[i] = x
  end

  def all = @v
end

4.times do |kind|
  s = Slots.new(kind)
  seen = s.all
  s[1] = 5
  s[0] = wide(1)
  p s.all, seen.equal?(s.all), seen.sum
end

a = [0, 0]
b = a
a[0] = wide(1)
b[1] = 3
p a, b

c = Array.new(3, 0)
c.fill(wide(-1))
p c

d = [1, 2]
d.map! { |x| wide(x) }
p d, d.max

e = Array.new(2) { [0, 0] }
e[1][0] = wide(3)
p e, e.flatten.sum

# a fill that may be nil
pick = ->(q) { q ? 1 : nil }
g = Array.new(2, pick.call(false))
g[1] = wide(1)
h = Array.new(2, pick.call(true))
h[1] = wide(1)
p g, h

# one given small Integers alone stays as it was
f = [3, 1, 2]
f[0] = 9
p f, f.sort, f.sum
