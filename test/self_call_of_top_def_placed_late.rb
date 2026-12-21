# `self.m` in another class's method, m a top-level def a call may run
# ahead of: the call finds it once it is defined.
mapx if ARGV.size > 99
def mapx = :top_mapx
class E
  def c = self.mapx
  def d = self.other
  def e(x) = self.twice(x)
end
p E.new.c
begin
  E.new.d
rescue NoMethodError => ex
  p [ex.class, ex.name]
end
def other = :o
p E.new.d
begin
  E.new.e(2)
rescue NoMethodError => ex
  p [ex.class, ex.name]
end
def twice(x) = x * 2
p E.new.e(2)
