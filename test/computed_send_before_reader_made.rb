# A send that runs before the reader of its name is made, or after it is removed, reaches Kernel's function: a reader
# of a subclass, of the class side, and one named like a conversion function.
class A; def go(n, *a) = send(n, *a); end
class B < A; end
p B.new.go(:rand).class
class B; attr_reader :rand; end
p B.new.rand
class C < A; attr_reader :srand; remove_method :srand; end
p C.new.go(:srand).class
class D; def self.go(n, *a) = send(n, *a); end
puts D.go(:format, "%03d", 7)
class D; class << self; attr_accessor :format; end; end
D.format = "s"
puts D.format
class E; end
e = E.new
p e.send(:Integer, "3")
class E; attr_reader :Integer; end
p e.Integer
