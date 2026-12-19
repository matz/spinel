# A prepend that may not run keeps its place in front of the class once a
# later reopening prepends another module whose method calls super.
module P1; def t = "p1" + super; end
module P2; def t = "p2" + super; end
module P3; def u = "p3" + super; end
module P4; def u = "p4" + super; end
class T
  prepend P1 if ARGV.size < 100
  def t = "t"
  prepend P3 if ARGV.size < 50
  def u = "u"
end
class T
  prepend P2
  prepend P4 if ARGV.size < 10
end
p T.new.t, T.new.u
module I1; def v = "i1" + super; end
module I2; def v = "i2" + super; end
class B; def v = "b"; end
class C < B
  include I1 if ARGV.size < 100
end
class C
  include I2
end
p C.new.v
S = Struct.new(:x) do
  prepend P1 if ARGV.size < 100
  def t = "s"
end
class S
  prepend P2
end
p S.new(1).t
p T.ancestors.take(5)
