# A Class or Module read out of a mixed Array is boxed; frozen? reads the
# class's own flag (false until the class is frozen), and freeze through
# the boxed value sets that flag, as on the class itself.
class Plain; end
class Chilled; end
module Mixin; end
module Sealed; end

p [String, []][0].frozen?
p [Integer, 1][0].frozen?, [Comparable, 1][0].frozen?
p [Plain, "x"][0].frozen?, [Mixin, 2.5][0].frozen?
p [:sym, 1][0].frozen?

def frozen_state(v)
  v.frozen?
end
p frozen_state(Plain), frozen_state(1), frozen_state("s".dup)

box = [Chilled, 1]
p box[0].freeze.equal?(Chilled)
p Chilled.frozen?, box[0].frozen?, Plain.frozen?

mods = [Sealed, nil]
mods[0].freeze
p Sealed.frozen?, mods[0].frozen?, Mixin.frozen?

[Plain, 3].each { |v| p v.frozen? }
p [Plain, :a].map(&:frozen?)
