# An alias of a class's builtin new (or a Struct's []) under a condition
# the run decides, in `class << R` or in `class << self` in the class body:
# the new name answers once the branch has run, keywords and all
class Q; end
class << Q
  alias mk new if ARGV.empty?
end
p Q.mk.class
class W
  class << self
    alias mk2 new if ARGV.empty?
  end
end
p W.mk2.class
class P0; def initialize(a, b: 2) = (@s = a + b); attr_reader :s; end
class << P0
  if ARGV.empty?
    alias mk new
  else
    alias mk2 new
  end
end
p P0.mk(1, b: 5).s, P0.respond_to?(:mk), P0.respond_to?(:mk2)
P0.mk(1) { }
S0 = Struct.new(:a, :b)
class << S0
  alias_method :row, :[] unless ARGV.size > 0
end
p S0.row(1, 2)
