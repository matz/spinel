# Two `class M::E < T` headers with `Object.send(:const_set, :T, U)` between
# them: the second reads U. CRuby raises superclass mismatch, so spinel
# refuses the program.
T = Class.new
U = Class.new
module M; end
class M::E < T; end
Object.send(:const_set, :T, U)
class M::E < T; end
p M::E.superclass == U
