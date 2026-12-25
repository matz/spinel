class A; class << self; attr_writer :label; end; def self.label = "A r:#{@label}"; end
class B < A; class << self; attr_reader :label; end; end
class C < B; end
A.label = "a"; B.label = "b"; C.label = "c"
ks = [A, B, C]
ks.each { |k| p(k.label) }
p C.label
