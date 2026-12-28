# The Method of a method a class takes from a module, where the class includes
# it and so may its superclass: owner and super_method, whichever has it.
module N
  def two = 2
end
class B
  def two = 0
end
YES = ARGV.empty?
NO = ARGV.size > 5

class P1 < B; include N if YES; end
class C1 < P1; include N; end
m = C1.new.method(:two)
p m.owner, m.call, m.unbind.owner, C1.instance_method(:two).owner
s = m.super_method
p s.owner, s.call, s.super_method

class P2 < B; include N if NO; end
class C2 < P2; include N; end
m2 = C2.new.method(:two)
p m2.owner, m2.call, C2.instance_method(:two).owner
s2 = m2.super_method
p s2.owner, s2.call, s2.super_method

# with nothing behind the module
class P3; include N if YES; end
class C3 < P3; include N; end
p C3.new.method(:two).owner, C3.new.method(:two).super_method
class P4; include N if NO; end
class C4 < P4; include N; end
p C4.new.method(:two).owner, C4.new.method(:two).super_method

# under a global the superclass sets
$has = false
class P5
  if YES
    include N
    $has = true
  end
end
class C5 < P5; include N unless $has; end
p C5.new.method(:two).owner, C5.new.method(:two) == C5.new.method(:two)
