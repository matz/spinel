# A prepend of a module that includes Kernel puts Kernel#=== ahead of
# Module#=== on M's singleton chain: `M === K` is then false.
module M; end
module W; include Kernel; end
class K; extend M; end
M.singleton_class.prepend(W)
p(case K when M then 1 else 2 end)

# the include of Kernel runs in a method of the prepended module
module M2; end
class K2; extend M2; end
module W2; def self.add = include(Kernel); end
W2.add
M2.singleton_class.prepend(W2)
p(case K2 when M2 then 1 else 2 end)
