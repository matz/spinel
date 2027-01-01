# `class << self; attr_reader :x; end` in a method, where a builtin parent answers the name already: an Array, a Hash,
# a String, an exception, a Struct member, and names every object has.
class A < Array
  def on
    class << self; attr_accessor :first, :size; end
    @first = 7
    @size = 9
    [first, size]
  end
end
a, b = A.new([1, 2]), A.new([3])
p b.first, b.size, a.on, a.first, a.size, b.first, b.size, a, a.dup.first
x = [a, b, [5]]
p x.map { |v| v.first }, x[2].size
class E < StandardError
  def on
    class << self; attr_reader :message; end
    @message = "own"
    message
  end
end
e, f = E.new("e"), E.new("f")
p e.message, e.on, e.message, f.message
class S < Struct.new(:q, :r)
  def on
    class << self; attr_accessor :q; end
    @q = 9
    [q, self.q]
  end
end
s, t = S.new(1, 2), S.new(3, 4)
p s.q, s.on, s.q, t.q, s, s.r
s.q = 11
p s.q, s[:q]
class Ar < Array
  def on
    class << self; attr_reader :size, :last, :join; end
    @size = 9
    self
  end
end
a, b = Ar.new([1, 2]), Ar.new([3, 4, 5])
p b.size + 1, b.last * 2, b.join + "x", b.size.times.map { |i| b[i] }, [b.size, 1].max, b.size > 2, b.sum
a.on
p b.size + 1, a.size + 1, a.last, a.length, a.map { |v| v + 1 }, "#{a}", a + b, b.join("-")
class St < String
  def on
    class << self; attr_reader :length, :upcase; end
    @length = 40
    self
  end
end
t, u = St.new("ab"), St.new("cd")
t.on
p t.length, u.length + 1, u.upcase + "!", t, t + "z", t == "ab", t.size
class Ex < ArgumentError
  def on
    class << self; attr_reader :message, :backtrace; end
    @message = "mine"
    self
  end
end
e, f = Ex.new("e").on, Ex.new("f")
p e.message, f.message + "!", f.message.size, f.backtrace, "#{f}", f
begin
  raise f
rescue ArgumentError => g
  p g.message, g.backtrace.class
end
class Hs < Hash
  def on
    class << self; attr_reader :keys, :size; end
    @keys = [:k]
    self
  end
end
d, h = Hs.new, Hs.new
d[:a] = 1
h[:b] = 2
d.on
p d.keys, h.keys, h.keys.first, h.size + 1, d, h, d.size
class Ob
  def foo = 1
  def on
    class << self; attr_reader :class; end
    @class = 5
    self.class
  end
end
x = Ob.new
p x.class
y = Ob.new
p y.on, y.class
p x.class
