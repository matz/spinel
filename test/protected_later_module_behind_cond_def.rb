# A later module's protected def behind a class's def under a condition that
# does not hold is protected: a call from outside raises NoMethodError, a
# call from an instance of the class runs it, as in CRuby.
class C
  z = !ARGV.empty? && (def chosen = 1)
  def ask(o) = o.chosen
end
module L; protected def chosen = 2; end
class C; include L; end
p((C.new.chosen rescue $!.class))
p C.new.ask(C.new)

# ...and where the condition holds the class's public def answers
class D
  z = ARGV.empty? && (def chosen = 1)
end
module LD; protected def chosen = 2; end
class D; include LD; end
p D.new.chosen
