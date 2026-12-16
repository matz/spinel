# public_method and method raise NameError with the name and receiver
# (the class) CRuby's carries; a method Ruby makes private wherever it
# is defined (initialize, respond_to_missing?) is refused as private.
def t
  yield
rescue NameError => e
  r = (e.receiver rescue :norecv)
  p [e.class, e.message, e.name, r]
end
class P
  private def hid = 1
  def self.cm = 2
  private_class_method def self.pcm = 3
end
class K < P; end
t { K.new.public_method(:hid) }
t { K.new.method(:zz) }
t { K.public_method(:pcm) }
t { K.method(:nope) }
t { nil.public_method(:puts) }
t { nil.method(:nope) }
t { :s.public_method(:initialize) }
t { 1.5.public_method(:format) }
t { {}.public_method(:initialize) }
def pick(i) = [1, "a", K.new][i]
x = pick(1)
t { x.public_method(:initialize) }
t { x.public_method(:puts) }
t { x.method(:nope) }
p 1.method(:puts).call("hi") rescue p $!
class A2; def initialize(x = 1); @x = x; end; end
class B2; end
t { A2.new.public_method(:initialize) }
t { B2.new.public_method(:initialize) }
t { B2.new.public_method(:respond_to_missing?) }
t { A2.new.public_method(:initialize_copy) }
p A2.new.method(:initialize).arity
