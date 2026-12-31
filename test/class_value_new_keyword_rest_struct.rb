# `r.new(x, **k)` on a Class value that is a Struct or a Data class: an empty **k is no argument.
def t; p yield; rescue NameError, ArgumentError, TypeError => e; puts "#{e.class}: #{e.message}"; end
D = Data.define(:a)
S = Struct.new(:a)
S2 = Struct.new(:a, :b)
class P1; def initialize(x, k: 1) = (@x = x; @k = k); end
class P2; def initialize(x) = @x = x; attr_reader :x; end
def mk(r, x, **k) = r.new(x, **k)
t { mk(D.itself, 5) }
t { mk(S.itself, 5) }
t { mk(S.itself, 5, b: 1) }
t { mk(S2.itself, 5, b: 1) }
t { mk(S2.itself, 5) }
t { mk(P1.itself, 5, k: 3).instance_variable_get(:@k) }
t { mk(P2.itself, 5).x }
t { mk(P2.itself, 5, k: 3) }
t { mk(D.itself, 5, k: 3) }
t { mk(Array.itself, 2) }
t { mk(String.itself, "a", capacity: 3) }
DD = Data.define(:a)
KSS = Struct.new(:a, keyword_init: true)
def mk3(r, **k) = r.new(**k)
t { mk(DD.itself, 5) }
t { mk3(DD.itself, a: 5) }
t { mk3(KS.itself, a: 5) }
SS = Struct.new(:a, :b)
t { mk3(SS.itself, a: 5) }
t { mk(SS.itself, 5, b: 2) }
t { mk(SS.itself, 5) }
