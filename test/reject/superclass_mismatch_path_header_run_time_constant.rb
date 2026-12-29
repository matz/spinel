# A reopened path header (`class M::E < X`) whose superclass is a constant
# that holds a class only the run picks: spinel cannot tell whether CRuby
# raises superclass mismatch there, so it refuses the program.
class S; end
class U; end
X = [S, U][ARGV.size]
module M; end
class M::E < S; end
class M::E < X; def q = 1; end
p M::E.new.respond_to?(:q)
