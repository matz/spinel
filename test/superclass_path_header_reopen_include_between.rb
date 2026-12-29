# Two `class M::E < T` headers with an include of Comparable between them:
# Comparable holds no constant, so both read the same T and the second
# header reopens the class.
class S; end
def mk = S
T = mk
module M; end
class M::E < T; end
include Comparable
class M::E < T; def x = 1; end
p M::E.new.x
