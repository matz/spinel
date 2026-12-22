# A call that runs after an include and before the class's own def of the
# same name answers from the module; before the include, from what
# answered then (the superclass's method, method_missing, NoMethodError).
class Base
  def kept = :base
end
module Tail
  def kept = :tail
end
class C < Base
  def ask = kept
end
r = [C.new.ask]
class C
  include Tail
end
r << C.new.ask
class C
  def kept = :own
end
r << C.new.ask
p r

module T2
  def word = :t2
end
class D
  def method_missing(n, *a) = [:mm, n]
  def ask = word
end
r = [D.new.ask]
class D
  include T2
end
r << D.new.ask
class D
  def word = :own
end
r << D.new.ask
p r

# the call in a method of another module the class includes
module Inner
  def greet = said
end
class E
  include Inner
end
r = [(E.new.greet rescue :none)]
module Said
  def said = :said
end
class E
  include Said
end
r << E.new.greet
class E
  def said = :own
end
r << E.new.greet
p r

# two includes of the name before the def: the later one answers
module A1
  def two = :a1
end
module A2
  def two = :a2
end
class F
  def ask = two
end
r = [(F.new.ask rescue :none)]
class F
  include A1
end
r << F.new.ask
class F
  include A2
end
r << F.new.ask
class F
  def two = :own
end
r << F.new.ask
p r

# include, def, include again: the own def answers after the def
module Again
  def ag = :again
end
class G
  def ask = ag
end
r = [(G.new.ask rescue :none)]
class G
  include Again
end
r << G.new.ask
class G
  def ag = :own
end
r << G.new.ask
class G
  include Again
end
r << G.new.ask
p r

# through send, public_send, respond_to?, method_defined? and a boxed receiver
module Look
  def look = :look
end
class H
end
def ask(o)
  b = [o, 1][0]
  [(o.look rescue :none), (o.send(:look) rescue :none), (o.public_send(:look) rescue :none),
   o.respond_to?(:look), H.method_defined?(:look), (b.look rescue :none)]
end
p ask(H.new)
class H
  include Look
end
p ask(H.new)
class H
  def look = :own
end
p ask(H.new)

# at the top level
module Inner2
  def greet2 = kept2
end
include Inner2
p((greet2 rescue :none))
module Tail2
  def kept2 = 1
end
include Tail2
p greet2
def kept2 = 2
p greet2
