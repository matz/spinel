# A module's prepend under a condition its body decides reaches the
# classes that include or prepend the module: in front of the module's
# methods where it ran, absent where it did not.
module T1; def m = "t1:" + super; end
module T2
  prepend T1 if ARGV.empty?
  def m = "t2"
end
module T4
  prepend T1 if ARGV.size > 99
  def m = "t4"
end
class B; include T2; end
class C; include T2; def m = "c"; end
class D; include T4; end
p B.new.m, C.new.m, D.new.m
p B.ancestors.take(3), D.ancestors.take(3)

module P1; def k = 1; def n = 5; end
module P2
  if ARGV.empty?
    prepend P1
  end
  def k = 2
end
class E; prepend P2; def k = 3; end
p E.new.k, E.new.n, E.ancestors.take(3)
module P3; include P2; end
class F; include P3; end
p F.new.k
