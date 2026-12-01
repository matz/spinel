# `recv.attr ||= rhs` and `recv.attr &&= rhs` through a writer the program
# writes out, where rhs is a call of a method the program defines nowhere.
# The reader's value decides whether rhs runs.
class Box
  attr_reader :v, :s, :f, :a, :o, :y, :t
  def v=(x)
    @v = x * 10
  end
  def s=(x)
    @s = x + "!"
  end
  def f=(x)
    @f = x + 0.5
  end
  def a=(x)
    @a = x + [0]
  end
  def o=(x)
    @o = x
  end
  def y=(x)
    @y = x
  end
  def t=(x)
    @t = x
  end
  def fill
    self.v ||= 3
    self.v ||= inner
    @v
  end
  def refill
    self.v &&= inner
  end
end

# a reader the program writes out
class Slot
  def f
    @f
  end
  def f=(x)
    @f = x + 0.5
  end
  def r
    @r
  end
  def r=(x)
    @r = x
  end
  def h
    @h
  end
  def h=(x)
    @h = x
  end
end

b = Box.new
p(b.v ||= 7)
p(b.v ||= side)
b.v ||= side
p b.v

p(b.s ||= "a")
p(b.s ||= side)
p(b.f ||= 1.0)
p(b.f ||= side)
p(b.a ||= [1])
p(b.a ||= side)
p((b.o ||= Box.new).class)
p((b.o ||= side).class)
p(b.y ||= :a)
p(b.y ||= side)
p(b.t ||= true)
p(b.t ||= side)
p(b.v ||= b.nope)
p(b.f ||= b.nope)
p(b.v ||= Nope)

s = Slot.new
p(s.f ||= 1.0)
p(s.f ||= side)
p(s.r ||= (1..3))
p(s.r ||= side)
p(s.h ||= { a: 1 })
p(s.h ||= side)
begin
  p(s.f &&= side)
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
p s.f

c = Box.new
p c.fill
begin
  c.refill
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end

d = Box.new
p(d.v &&= side)
p(d.s &&= side)
p(d.f &&= side)
begin
  p(d.v ||= side)
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
begin
  d.s ||= side
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
begin
  p(b.v &&= side)
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
begin
  d.f ||= side
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
begin
  p(b.f &&= b.nope)
rescue NoMethodError => e
  puts "#{e.class}: #{e.name}"
end
begin
  p(b.s &&= Nope)
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
p d.v
p d.s
p d.f
p b.v
p b.s
p b.f

# a writer whose Integer parameter is nil at one call
class Opt
  attr_reader :n
  def n=(x)
    @n = x
  end
end
o = Opt.new
o.n = nil
p(o.n ||= 7)
p(o.n ||= side)
o.n = nil
begin
  o.n ||= side
rescue NameError => e
  puts "#{e.class}: #{e.name}"
end
p(o.n &&= side)
