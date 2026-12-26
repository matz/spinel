# A diamond of three levels of includes with a conditional include at each: the
# compiler freed its table of the class's modules twice and aborted. The
# constant at the bottom, made under a condition, is read through all of it.

module Empty; end
class Leaf
  def v = 1
end

module A0; CX = Leaf if ARGV[0] == "y"; end
module B0; end
module A1; include A0; include B0; include Empty if ARGV[0] == "z"; end
module B1; include A0; include B0; include Empty if ARGV[0] == "z"; end
module A2; include A1; include B1; include Empty if ARGV[0] == "z"; end
module B2; include A1; include B1; include Empty if ARGV[0] == "z"; end
module A3; include A2; include B2; include Empty if ARGV[0] == "z"; end
module B3; include A2; include B2; include Empty if ARGV[0] == "z"; end
class C; include A3; end
puts((C::CX.new.v rescue "none"))

module D0; CY = Leaf if ARGV.empty?; end
module E0; end
module D1; include D0; include E0; include Empty if ARGV[0] == "z"; end
module E1; include D0; include E0; include Empty if ARGV[0] == "z"; end
module D2; include D1; include E1; include Empty if ARGV[0] == "z"; end
module E2; include D1; include E1; include Empty if ARGV[0] == "z"; end
module D3; include D2; include E2; include Empty if ARGV[0] == "z"; end
class F; include D3; end
puts((F::CY.new.v rescue "none"))
