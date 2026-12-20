# A constant written through the path of a class opened under `if`, or of a
# constant alias set under `if`, is that class's even where another class
# elsewhere has the same last name, and a later top-level constant of the
# name stays apart. A path through an alias that did not run raises
# NameError ahead of the value.

if ARGV.empty? then class Leaf; end end
module Lhs
  class Leaf; end
end
Lhs::Leaf::SIZE = 5
Leaf::SIZE = 6
SIZE = 0
p Leaf::SIZE, Leaf.const_get(:SIZE), Lhs::Leaf::SIZE, SIZE

class Twig; end
module Ltw
  class Twig; end
end
module Rtw
  if ARGV.empty? then Twig = Ltw::Twig end
end
Rtw::Twig::WIDTH = 7
WIDTH = 0
p Ltw::Twig::WIDTH, WIDTH, Twig.const_defined?(:WIDTH, false)

module Stw
  if ARGV.size > 5 then Twig = Ltw::Twig end
end
begin
  Stw::Twig::DEPTH = 8
rescue NameError => e
  p e.message
end
DEPTH = 1
p DEPTH, Ltw::Twig.const_defined?(:DEPTH)
