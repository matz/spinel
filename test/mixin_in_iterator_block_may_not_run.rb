# An include or prepend in the block of an iterator over a receiver the
# syntax does not type (ARGV, a local) takes effect only where the block
# runs: not at all for an empty receiver, once or more otherwise.
module T1; def m = 1; end

module T2
  ARGV.each { prepend T1 }
  def m = 2
end
class A; include T2; end
p A.ancestors.take(3)
p T2.ancestors

class B
  ARGV.each { prepend T1 }
end
p B.ancestors.take(3)

module T3
  ARGV.each { include T1 }
end
p T3.ancestors

class C
  def m = 2
  ARGV.each { include T1 }
end
p C.ancestors.take(3), C.new.m

class D
  def m = 2
  xs = [1]
  xs.each { prepend T1 }
end
p D.ancestors.take(3), D.new.m

class E
  def m = 2
  xs = []
  xs.each { prepend T1 }
end
p E.ancestors.take(3), E.new.m

class F
  def m = 2
  ys = [1, 2]
  ys.each { include T1 }
end
p F.ancestors.take(3), F.new.m
