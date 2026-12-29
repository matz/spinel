# A reopened class whose superclass is a constant that holds a class only
# the run picks (`X = c ? S : U`): spinel cannot tell whether CRuby raises
# superclass mismatch there, so it refuses the program.
class S; end
class U; end
X = ARGV.empty? ? S : U
class E < S; end
class E < X; def q = 1; end
p E.new.respond_to?(:q)
