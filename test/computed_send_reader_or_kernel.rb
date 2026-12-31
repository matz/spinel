# Kernel private function or reader by the class of self at run time, and by whether the attr_reader has run yet.
class A; def go(n) = send(n); end
class B < A; attr_reader :rand; def initialize; @rand = 5; end; end
class C < A; end
class D2 < A; def rand = :d; end
[B, C, D2].each { |k| v = k.new.go(:rand); p v.is_a?(Float) ? Float : v }

class Lt; def go(n) = send(n); end
p Lt.new.go(:rand).class
class Ls < Lt; attr_reader :rand; def initialize; @rand = "late"; end; end
p Ls.new.go(:rand)
p Lt.new.go(:rand).class

class Lb; def initialize; @srand = "later"; end; def go(n) = send(n); end
p Lb.new.go(:srand).class
class Lb; attr_reader :srand; end
p Lb.new.srand

class Un; attr_reader :rand; def initialize; @rand = 1; end; def go(n) = send(n); end
p Un.new.go(:rand)
class Un; undef_method :rand; end
begin; p Un.new.go(:rand); rescue NameError => e; p e.class; end

class W; attr_writer :rand; def go(n) = send(n); end
p W.new.go(:rand).class
