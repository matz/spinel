# A Method of a class's `new` that the program does not define (Class#new)
# has no compiled function to bind, but one that is only read runs
# nothing: its name and class answer as in CRuby, kept in a local or not,
# and one never read compiles too. A Method of a class made at run time
# answers its class the same way.
class K
  def initialize(a = 1) = @a = a
end
m = K.method(:new)
p m.name
p m.class
unused = K.method(:new)
p K.method(:new).name
def mk = Class.new { def hi = 1 }
k = mk
m2 = k.method(:new)
p m2.class
p m2.name
