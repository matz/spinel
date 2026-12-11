# A bare call of a name that a module defined and included under the same
# condition defines is refused: CRuby finds the method only if the branch ran.
if ARGV.empty?
  module CondMod
    def from_cond = :yes
  end
  include CondMod
end
p (from_cond rescue $!.class)
