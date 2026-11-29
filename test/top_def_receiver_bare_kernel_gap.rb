# spinel: not-cruby -- CRuby runs Kernel#binding for the calls on another object and on main below; Spinel has no route for it and raises NotImplementedError there, as main's call does
# A top-level def that calls a bare `binding` beside a class that defines
# its own `binding`, run on an instance of that class, on another object
# and on main: the class's method answers its own instance, and the others
# run Kernel's, which Spinel answers with its gap, not with a
# NoMethodError for a private method.
def attempt(label)
  p [label, yield]
rescue NotImplementedError, NoMethodError => e
  p [label, e.class, e.message]
end
class K; def binding = :kb; end
public def pv(x) = [binding, x]
attempt(:own) { K.new.pv(1) }
attempt(:other) { 5.pv(2) }
attempt(:main) { pv(3) }
