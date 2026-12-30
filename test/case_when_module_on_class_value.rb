# `case` on a Class value with a module label: a class that extends the
# module (or a module that includes it, or a superclass that extends it)
# matches, as `M === k` does. A class that does not, does not.
module M; end
module N; include M; end
module Other; end
class K; extend M; end
class Sub < K; end
class J; extend N; end
class Plain; end
class CL; end
CL.extend(Comparable)
module Mod2; include M; end
module Mod3; extend M; end

def pick = Sub

k = K
p(case k when M then 1 else 2 end)
p(case Sub when M then 1 else 2 end)
p(case Plain when M then 1 else 2 end)
p(case k when Other, M then 1 else 2 end)
p(case k
  in M then 1
  else 2
  end)
p(case Plain
  in M then 1
  else 2
  end)
p(case Mod3 when M then 1 else 2 end)
p(case Mod2 when M then 1 else 2 end)
p(case J when M then 1 else 2 end)
p(case CL when Comparable then 1 else 2 end)
p(case Plain when Comparable then 1 else 2 end)
@iv = J
p(case @iv when M then :yes else :no end)
p(case pick when M then :yes else :no end)
p(case k when Kernel then :kernel else :no end)
maybe = [nil, K][1]
p(case maybe when M then :yes else :no end)
none = [nil, K][0]
p(case none when M then :yes else :no end)
p [K, Plain].map { |c| case c when M then 1 else 0 end }
X = M
p(case K when X then 1 else 2 end)
p(case Plain when X then 1 else 2 end)
