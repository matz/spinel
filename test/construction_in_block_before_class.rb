# A block kept before its class exists constructs whenever it is called: with BasicObject's initialize until the
# program makes one, in a method, a lambda or a later reopening, and with that one from there on.
class Holder
  def each(&b)
    @b = b
    self
  end
  def run = @b.call
end

lam = Holder.new
lam.each { InLambda.new.v }
class InLambda
  def v = @v
end
p lam.run
mk = lambda { InLambda.class_eval { def initialize = @v = 7 } }
p lam.run
mk.call
p lam.run

meth = Holder.new
meth.each { InMethod.new.v }
class InMethod
  def v = @v
end
p meth.run
def make = InMethod.class_eval { def initialize = @v = 8 }
p meth.run
make
p meth.run

again = Holder.new
again.each { Reopened.new.v }
class Reopened
  def v = @v
end
p again.run
class Reopened
  def initialize = @v = 9
end
p again.run

# one that every object of the class has
whole = Holder.new
whole.each { Whole.new.v }
class Whole
  def initialize = @v = 10
  def v = @v
end
p whole.run
