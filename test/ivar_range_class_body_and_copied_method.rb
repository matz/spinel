# An instance variable a class or module body writes is the class's own, and one a module's method writes is that of each
# class that extends or includes the module: a Range in one leaves another's Integer as it is.
class A; @r = (1..2); def self.r = @r; def self.pick = [1, 2, 3, 4][@r]; end
class B; @r = 1; def self.r = @r; def self.pick = [5, 6, 7][@r]; end
class C < A; def self.r2 = @r; end
class D < A; @r = 0; def self.pick = super; end
module M
  @r = (0..1)
  def self.pick = "hello"[@r]
end
module Keep
  def keep(v = nil)
    if v.nil? then @k = 1 else @k = v end
    @k
  end
  def kept = [7, 8, 9][@k]
end
class E1; extend Keep; end
class E2; extend Keep; def self.mine = "xyz"[@k]; end
class E3; include Keep; def mine = "pqr"[@k]; end
p A.r, A.pick, B.r, B.pick, C.r2, C.r, D.pick, M.pick
E1.keep; E2.keep(1..2); p E1.kept, E2.kept, E2.mine
e = E3.new; e.keep(0..1); p e.kept, e.mine
if ARGV.empty?
  class F; @q = (0..1) if ARGV.empty?; def self.q = @q; end
end
p [1, 2, 3][F.q]
