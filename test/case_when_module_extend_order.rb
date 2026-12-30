# `case` on a Class value with a module label, where the extend runs after
# the case: the class does not match until the extend has run, as in CRuby.
module M; end
class K; end
class Q; end
p(case K when M then 1 else 2 end)
K.extend(M)
p(case K when M then 1 else 2 end)
p(case Q when M then 1 else 2 end)
