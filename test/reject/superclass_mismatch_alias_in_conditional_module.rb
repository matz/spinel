# A reopened class whose superclass is a constant written in a module body
# that may not run (the body is under an if): CRuby raises superclass
# mismatch only when the body is skipped, so spinel refuses the program.
class S; end
class U; end
T = U
if ARGV.size > 0
  module M
    T = S
  end
end
module M
  class C < S; end
  class C < T; def x = 1; end
end
p M::C.new.x
