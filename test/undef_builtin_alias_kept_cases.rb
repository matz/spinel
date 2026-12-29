# An undef of a builtin method after an alias: cases where the call must still raise
class Integer
  def tri = self.abs * 3
  def abs = 100
  undef_method :abs
end
begin; p(-3.tri); rescue NoMethodError => e; puts e.message; end

class Array
  alias_method :f3, :first
  private :f3
  undef_method :first
end
p((begin; [1].f3; rescue NoMethodError => e; e.class; end))

# an alias that never runs, then the undef
if [1].size > 5
  class Array; alias_method :f4, :min; end
end
class Array; undef_method :min; end
p((begin; [1].f4; rescue NoMethodError => e; e.class; end))

# a def of the name in Object, then an undef in Integer
class Object; def even? = 100; end
class Integer
  def ev = self.even?
  undef_method :even?
end
p((3.ev rescue "raised"))

# a history too long to track, then an undef
class Integer
  def abs = 1
  def abs = 2
  def abs = 3
  def abs = 4
  def abs = 5
  def abs = 6
  def abs = 7
  def abs = 8
  def abs = 9
  def abs = 10
  def abs = 11
  def abs = 12
  def abs = 13
  def abs = 14
  def abs = 15
  def abs = 16
  def abs = 17
  def abs = 18
  def abs = 19
  def abs = 20
  def abs = 21
  def abs = 22
  def abs = 23
  def abs = 24
  def abs = 25
  def abs = 26
  def abs = 27
  def abs = 28
  def abs = 29
  def abs = 30
  def abs = 31
  def abs = 32
  def abs = 33
  def abs = 34
  def abs = 35
  def abs = 36
  def abs = 37
  def abs = 38
  def abs = 39
  def abs = 40
  def abs = 41
  def abs = 42
  def abs = 43
  def abs = 44
  def abs = 45
  def abs = 46
  def abs = 47
  def abs = 48
  def abs = 49
  def abs = 50
  def abs = 51
  def abs = 52
  def abs = 53
  def abs = 54
  def abs = 55
  def abs = 56
  def abs = 57
  def abs = 58
  def abs = 59
  def abs = 60
  def abs = 61
  def abs = 62
  def abs = 63
  def abs = 64
  def abs = 65
  undef_method :abs
  def tri = self.abs * 3
end
p((begin; 5.tri; rescue NoMethodError => e; e.class; end))
