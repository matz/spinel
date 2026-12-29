# A path header reopened with the same superclass constant, whose one write
# may not run (`T = S if ...`): both headers read one class, so the reopen
# keeps its superclass.
class S; end
T = S if ARGV.empty?
module M; end
class M::E < T; end
class M::E < T; def x = 2; end
p M::E.new.x
p M::E.superclass
