# An exception takes an object given as its message by its to_str, then by its to_s, as Kernel#String does.
class S; def initialize(v) = (@v = v); def to_str = @v; end
def t = (p yield; 0)
t { RuntimeError.new(S.new("n")).message }
t { RuntimeError.new(S.new("n")).to_s }
t { RuntimeError.new(S.new("n")).full_message(highlight: false).include?("n (Run") }
t { StandardError.new(S.new("n")).inspect }
class E < StandardError; end
t { E.new(S.new("n")).message }
class E2 < StandardError; def initialize(m) = super(m); end
t { E2.new(S.new("n")).message }
t { begin; raise RuntimeError, S.new("n"); rescue => e; e.message; end }
t { begin; raise E, S.new("n"); rescue => e; e.message; end }
t { begin; raise E.new(S.new("n")); rescue => e; e.message; end }
k = [RuntimeError, E][ARGV.size]
t { k.new(S.new("n")).message }
t { begin; raise k, S.new("n"); rescue => e; e.message; end }
t { RuntimeError.new("a").exception(S.new("n")).message }
v = [S.new("q"), 3][ARGV.size]
t { RuntimeError.new(v).message }
t { k.new(v).message }
t { begin; raise RuntimeError, v; rescue => e; e.message; end }
class B; def to_str = "ts"; def to_s = "s"; end
t { RuntimeError.new(B.new).message }
t { begin; raise RuntimeError, B.new; rescue => e; e.message; end }
class N; def to_s = "ss"; end
t { RuntimeError.new(N.new).message }
t { RuntimeError.new([1, nil]).message }
t { RuntimeError.new(:a).message }
class W; def to_str = 3; def to_s = "w"; end
t { begin; RuntimeError.new(W.new).message; rescue TypeError => e; e.message; end }
t { begin; KeyError.new(S.new("n"), receiver: 1, key: 2).message; end }
t { NameError.new(S.new("n"), :a).message }
t { SystemExit.new(3, S.new("n")).message }
t { KeyError.new(S.new("n"), receiver: 1, key: 2).message }
t { NameError.new(S.new("n"), :a).message }
t { SystemExit.new(3, S.new("n")).message }
t { NoMethodError.new(S.new("n"), :a).message }
t { FrozenError.new(S.new("n"), receiver: 1).message }
t { SystemExit.new(S.new("n")).message }
t { KeyError.new(S.new("n")).message }
t { StopIteration.new(S.new("n")).message }
t { Errno::ENOENT.new(S.new("n")).message }
t { SystemCallError.new(S.new("n"), 2).message }
t { LoadError.new(S.new("n")).message }
t { NameError.new(S.new("n")).message }
t { NameError.new(S.new("n"), receiver: 1).message }
t { SyntaxError.new(S.new("n")).message }
t { Interrupt.new(S.new("n")).message }
