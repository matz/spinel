# An include or prepend that may not run where its statement does, in a
# module's body under a run-time condition, in a rescued begin after a
# statement that may raise, in a loop or in an iterator's block, is among
# the ancestors once it ran, also of the classes that mix the module in;
# one that does not run is not.
module N1; end
module N2; end
module Deep; end
module N3; include Deep if ARGV.empty?; end
module Mod
  include N1 if ARGV.empty?
  include N2 if ARGV.size > 5
  include N3
end
class K; include Mod; end
p K.ancestors.take(6), Mod.ancestors, N3.ancestors
p K.include?(N1), K.include?(N2), K.new.is_a?(Deep), Deep === K.new, K < N2

module PM; end
module WithPre
  prepend PM if ARGV.empty?
end
class KP; include WithPre; end
p KP.ancestors.take(4), WithPre.ancestors

module R1; end
module R2; end
class Res
  begin
    include R1
    raise "x" if ARGV.empty?
    include R2
  rescue
  end
end
p Res.include?(R1), Res.include?(R2), Res.ancestors.take(3)

module I1; end
module I2; end
class Iter
  1.times { include I1 }
  0.times { include I2 }
end
p Iter.include?(I1), Iter.include?(I2), Iter.ancestors.take(3)

module P1; end
class Pre
  [].each { prepend P1 }
end
p Pre.ancestors.take(2), Pre.include?(P1)

class Loop
  i = 0
  while i < 2
    include N2 if i == 1
    i += 1
  end
end
p Loop.include?(N2), Loop.ancestors.take(2)
