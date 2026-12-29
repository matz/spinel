# A reopened class whose superclass is a constant with a nearer write that
# may not run (`T = S if c` in the module, `T = U` at the top level):
# CRuby raises superclass mismatch only when the write is skipped, so spinel
# refuses the program.
class S; end
class U; end
T = U
module M
  T = S if ARGV.empty?
  class C < S; end
  class C < T
    def x = 1
  end
end
p M::C.new.x
