# spinel: not-cruby -- CRuby answers the anonymous copy
# dup and clone of a Class or Module held in a boxed value would answer a new
# anonymous class or module, which a compiled program cannot make: the call
# raises NotImplementedError rather than answer the receiver itself.
k = [String, 1].first
p(begin; k.dup; rescue NotImplementedError => e; e.message; end)
m = [Comparable, 1].first
p(begin; m.clone; rescue NotImplementedError => e; e.message; end)
p(begin; m.clone(freeze: false); rescue NotImplementedError => e; e.message; end)
p(begin; k.clone(freeze: true); rescue NotImplementedError => e; e.message; end)
o = ["ab", 1].first
p o.dup, o.clone
