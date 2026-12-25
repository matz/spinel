# The ways a program gives a builtin class a constant of its own, which comes
# before the one a builtin above it has.
class Numeric; A = B = D = F = G = H = I = J = :inherited; end
class Integer
  D, _x = :target, 1
  F = :conditional if D
end
::Integer::A = :root_path
class Integer::B; end
module N; G = :sent; end
Integer.send(:include, N)
module Space
  module Mix; H = :nested_module; end
end
class Integer; include Space::Mix; end
p Integer::A, Integer::B, Integer::D, Integer::F, Integer::G, Integer::H

# a chain of modules
module M9; I = :deep; end
module M8; include M9; end
module M7; include M8; end
module M6; include M7; end
module M5; include M6; end
module M4; include M5; end
module M3; include M4; end
module M2; include M3; end
module M1; include M2; end
module M0; include M1; end
class Float; include M0; end
p Float::I

# ||= writes only where nothing above has the constant yet
class Float
  J ||= :not_written
end
p Float::J

# ... or has a nil or a false one
class Numeric; NIL_ONE = nil; FALSE_ONE = false; end
class Integer; NIL_ONE ||= 5; FALSE_ONE ||= 6; end
p Integer::NIL_ONE, Integer::FALSE_ONE

# the module nested in the class, not the top-level one of its name
module Same; OTHER = :top; end
class String
  module Same; NESTED = :own; end
  include Same
end
module Comparable; NESTED = :inherited; end
p String::NESTED

# modules that each include the next twice
module D24; WIDE = :wide; end
module D23; include D24; include D24; end
module D22; include D23; include D23; end
module D21; include D22; include D22; end
module D20; include D21; include D21; end
module D19; include D20; include D20; end
module D18; include D19; include D19; end
module D17; include D18; include D18; end
module D16; include D17; include D17; end
module D15; include D16; include D16; end
module D14; include D15; include D15; end
module D13; include D14; include D14; end
module D12; include D13; include D13; end
module D11; include D12; include D12; end
module D10; include D11; include D11; end
module D9; include D10; include D10; end
module D8; include D9; include D9; end
module D7; include D8; include D8; end
module D6; include D7; include D7; end
module D5; include D6; include D6; end
module D4; include D5; include D5; end
module D3; include D4; include D4; end
module D2; include D3; include D3; end
module D1; include D2; include D2; end
module D0; include D1; include D1; end
class Numeric; include D0; end
p Rational::WIDE

# a class reopened in a branch, and by its root path in a module
class Numeric; BRANCH = :inherited; end
module Enumerable; ROOT = :inherited; end
if ARGV.empty?
  class Complex; BRANCH = :own; end
end
module Around
  class ::Array; ROOT = :own; end
end
p Complex::BRANCH, Array::ROOT
