class C
  def second = 2
  def r1 = second
  def r2 = second()
  def r3(x) = second + x
  def r4 = self.second
end
p C.new.r1
class C
  undef second
end
[:r1, :r2, :r4].each { |m| begin; p C.new.send(m); rescue NameError => e; p [e.class, e.message, e.name]; end }
begin; p C.new.r3(1); rescue NameError => e; p [e.class, e.message]; end
class E
  def y = 1
  def r = y
end
class E; undef_method :y; end
begin; p E.new.r; rescue NameError => e; p e.class; end
