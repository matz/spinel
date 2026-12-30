# A prepend of a module that includes Kernel puts Kernel#=== ahead of
# Module#=== on M's singleton chain: `M === K` is then false.
module M; end
module W; include Kernel; end
class K; extend M; end
M.singleton_class.prepend(W)
p(case K when M then 1 else 2 end)
