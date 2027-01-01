# undef_method and remove_method given from outside the class: on its constant, by send, in a class_eval block.
module Out
  class K
    def self.method_undefined(n) = puts("undefined #{n}")
    def self.method_removed(n) = puts("removed #{n}")
    def a = 1
    def b = 2
    def c = 3
    def d = 4
    LIM = 5
  end
end
k = Out::K.new
p k.a, k.b
Out::K.undef_method :a, "b"
Out::K.send(:remove_method, :c)
p((k.a rescue $!.message), (k.b rescue $!.message), (k.c rescue $!.message), k.d)
begin
  Out::K.remove_method :zz
rescue NameError => e
  puts e.message
end
begin
  Out::K.undef_method :zz
rescue NameError => e
  puts e.message
end
p Out::K.instance_methods(false), k.respond_to?(:a)

class P
  def s = :p
  def t = :pt
end
class Q < P
  def s = :q
  def t = :qt
end
q = Q.new
p q.s, q.t
Q.class_eval do
  def u = [:u, s]
  undef_method :t
  remove_method :s
  attr_accessor :z
  alias_method :v, :u
  private :v
end
q.z = 3
p q.u, q.z, (q.t rescue $!.message), (q.v rescue $!.message), q.s

R = Class.new do
  def s = 1
end
p R.new.s
R.undef_method :s
p((R.new.s rescue $!.class))

S = Struct.new(:a, :b)
S.undef_method :b=
p(((S.new(1, 2).b = 3) rescue $!.class), S.new(1, 2).b, S.new(1, 2).respond_to?(:b=))

module M
  def s = 1
  def t = 2
end
class I
  include M
  def self.c = :c
end
p I.new.s, I.c
M.undef_method :s
M.class_eval { undef_method :t }
I.singleton_class.undef_method :c
p((I.new.s rescue $!.message), (I.new.t rescue $!.message), (I.c rescue $!.message))

class G
  def s = 1
  def t = 2
end
if G.method_defined?(:s)
  G.class_eval { undef_method :s }
end
G.send(:undef_method, :t) if G.method_defined?(:zz)
p((G.new.s rescue $!.message), G.new.t)
