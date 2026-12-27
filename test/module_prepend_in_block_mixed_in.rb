# A module's own prepend under a condition or in a block goes in front of the module where the module is prepended,
# extended or included, only if it ran.
module Low; def f(x = 1) = "Low(#{x})"; end
module High; def f(x = 1) = "High(#{x})"; end
module Top; def f(x = 1) = "Top>" + super; def top = :top; end

# (never runs)
module Never
  include Low
  ARGV.each { prepend High }
  prepend Top if ARGV.size > 0
  def f(x = 1) = "Never>" + super
end
# (runs once)
module Once
  include Low
  [ARGV.size].each { |n| prepend High if n == 0 }
  prepend Top if ARGV.empty?
  def f(x = 1) = "Once>" + super
end
# (the module it prepends is one it includes too)
module Twice
  include Low
  ARGV.each { prepend Low }
  def f(x = 1) = "Twice>" + super
end

class A1; class << self; prepend Never; end; end
class A2; class << self; prepend Once; end; end
class A3; class << self; prepend Twice; end; end
puts A1.f, A2.f(2), A3.f

class B1; prepend Never; def f(x = 0) = "B1"; end
class B2; prepend Once; def f(x = 0) = "B2"; end
class B3; prepend Twice; end
puts B1.new.f, B2.new.f(3), B3.new.f
p B1.new.respond_to?(:top), B2.new.respond_to?(:top), B2.ancestors.first(4)

class C1; extend Never; end
class C2; extend Once; end
class C3; extend Twice; extend Twice; end
puts C1.f, C2.f(4), C3.f
class C1; extend Never; end
class C2; extend Once; end
puts C1.f, C2.f
class D1 < C1; end
class D2 < C2; def self.f(x = 5) = "D2>" + super; end
[D1, D2].each { |k| puts k.f }

class E1; class << self; include Never; end; end
class E2; class << self; include Once; end; end
puts E1.f, E2.f
class F1; include Never; end
class F2; include Once; include Once; end
puts F1.new.f, F2.new.f

class G1; end
class G2; end
G1.extend(Never)
G2.extend(Once)
puts G1.f, G2.f
class H2; prepend High; prepend Once; def f(x = 0) = "H2"; end
puts H2.new.f
module M2; extend Once; end
puts M2.f(6)

# (one statement that prepends two modules)
module Pair1; def g = "Pair1>" + super; end
module Pair2; def g = "Pair2>" + super; end
module Both
  prepend Pair1, Pair2 if ARGV.empty?
  def g = "Both"
end
class I1; prepend Both; end
class I2; extend Both; end
class I3; include Both; end
puts I1.new.g, I2.g, I3.new.g

# (the class extends the prepended module itself later)
module Over; def h = "Over"; end
module Skipped; prepend Over if ARGV.size > 0; def h = "Skipped"; end
module Ran; prepend Over if ARGV.empty?; def h = "Ran"; end
class J1; extend Skipped; extend Over; end
class J2; extend Ran; extend Over; end
class J3; class << self; prepend Skipped; prepend Over; end; end
puts J1.h, J2.h, J3.h
class J4; extend Skipped; extend Over; extend Over; end
class J5; extend Ran; extend Over; extend Over; end
puts J4.h, J5.h
