# (...) forwarders into String methods, called with different numbers of arguments (ActiveSupport::SafeBuffer's)
class SB < String
  def initialize(str = "")
    @html_safe = true
    super
  end
  def html_safe? = @html_safe
  def capitalize(...)
    to_str.capitalize(...)
  end
  def capitalize!(...)
    @html_safe = false
    super
  end
  def chomp(...)
    to_str.chomp(...)
  end
  def chomp!(...)
    @html_safe = false
    super
  end
  def delete(...)
    to_str.delete(...)
  end
  def delete!(...)
    @html_safe = false
    super
  end
  def tr(...)
    to_str.tr(...)
  end
  def tr!(...)
    @html_safe = false
    super
  end
  def slice(...)
    to_str.slice(...)
  end
  def slice!(...)
    @html_safe = false
    super
  end
  def squeeze(...)
    to_str.squeeze(...)
  end
  def squeeze!(...)
    @html_safe = false
    super
  end
  def strip(...)
    to_str.strip(...)
  end
  def strip!(...)
    @html_safe = false
    super
  end
end
s = SB.new("  Hello World \n")
p s.strip, s.capitalize, s.chomp, s.chomp("\n"), s.delete("l"), s.tr("lo", "01"), s.slice(0, 3), s.slice(1..2), s.squeeze, s.squeeze("l")
p s.html_safe?
t = SB.new("aabb")
t.squeeze!
p t, t.html_safe?
u = SB.new("hello")
u.tr!("el", "ip")
u.capitalize!
p u
v = SB.new("hello")
p v.slice!(1, 2), v
w = SB.new("abc\n")
w.chomp!
w.delete!("a")
p w
x = SB.new("  x ")
x.strip!
p x
y = SB.new("aabbcc")
y.squeeze!("a")
p y
y.squeeze!
p y
z = SB.new("a-b")
z.delete!("-")
p z, z.html_safe?

class S2 < String
  def center(...) = to_str.center(...)
end
s2 = S2.new("ab")
p s2.center(6), s2.center(6, "*")
p s2.method(:center).parameters
class S5 < String
  def ljust(w, ...) = to_str.ljust(w, ...)
end
s5 = S5.new("ab")
p s5.ljust(4, "-"), s5.ljust(6, "+")
p s5.method(:ljust).parameters
