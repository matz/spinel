# Emitting === in the default lambda needs a different receiving class.
# The lambda and the next default still belong to Child's call.
class Matcher
  def self.===(x)
    self == Matcher && x == 1
  end
end
class Extra < Matcher; end
p(Extra === 1)

class Base
  def self.check(fn = ->(x) { case x; when Matcher then :yes; else :no; end }, owner = self)
    p fn.call(1), fn.call(0), owner, self
  end
end
class Child < Base; end

Child.method(:check).call
