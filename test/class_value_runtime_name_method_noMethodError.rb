class A; def self.cm = :A_cm; end
class B < A; def self.cm = :B_cm; end
k = [A, B][1]
nm = [:cm, :cm][1]
p k.method(nm).call
