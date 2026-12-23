S = Struct.new(:a)
class T < S; alias o to_s; end
p T.new(1).o
class E < StandardError; alias o inspect; end
p E.new("msg").o
D = Data.define(:a)
class U < D; alias o inspect; end
p U.new(a: 1).o
