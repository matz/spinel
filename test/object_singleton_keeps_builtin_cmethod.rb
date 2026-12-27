# A singleton method a program gives Object or BasicObject is found on every
# class, after the class's own builtin singleton methods: File.join and a
# Struct or Data class's members stay the builtin's.
class Object
  def self.join(*a) = "mine"
  def self.members = [:mine]
  def self.keyword_init? = :mine
  def self.mm = name
end
x = File.join("a", "b")
p x.length
S = Struct.new(:a)
p S.members
class P < S; end
p P.members
class Q < Struct.new(:b); end
p Q.members
D = Data.define(:x)
p D.members
class E < D; end
p E.members
K = Struct.new(:a, keyword_init: true)
p K.keyword_init?
p D.keyword_init?
p S.mm
class Foo; end
p Foo.members
C = Struct.new(:c) do
  def self.members = [:own]
end
class Child < C; end
p Child.members
class Own < S
  def self.members = [:sub]
end
p Own.members
