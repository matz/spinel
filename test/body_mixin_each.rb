# A list of modules mixed in one at a time in a class or module body: an Array
# literal, or a constant Array literal the program writes once.

module D1; def d1 = 1; end
module D2; def d2 = 2; end
module X1; def x1 = :x1; end
module X2; def x2 = :x2; end
module P1; def pp1 = [:p1, (defined?(super) ? super : nil)]; end
DEPS = [D1, D2]
class K
  DEPS.each { |d| include(d) }
  [X1, X2].each { |m| extend m }
  [P1].each { |m| prepend m }
  def pp1 = :k
end
p K.ancestors.take(4), K.new.d1, K.new.d2, K.x1, K.x2, K.new.pp1
module Mod
  DEPS.each { |d| include d }
end
class L; include Mod; end
p L.ancestors.take(4)
module Self1; def s1 = :s1; end
module V1; def v1 = :v1; end
VL = [V1]
class M
  [Self1].each { |m| self.include(m) }
end
x = class N; VL.each { |m| include m }; end
p M.new.s1, x, N.new.v1
module T1; def t1 = 1; end
module T2; def t2 = 2; end
TDEPS = [T1, T2]
class TK; TDEPS.each { |m| include m }; end
class TJ; TDEPS.each { |m| include m }; end
p TK.new.t1, TJ.new.t2, TJ.ancestors.take(3)
