# An undef of a Kernel function's name on a class's singleton side (its own,
# or a superclass's) takes the name away from the class: a send of it reaches
# the class's method_missing, as CRuby's lookup stops at the undef.
class K
  def self.method_missing(n, *a) = [:mm, n, a]
  class << self
    undef format
  end
end
p K.send(:format, "%d", 1)
p K.__send__(:format, "%d", 2)

class P
  class << self
    undef_method :sprintf
  end
end
class Q < P
  def self.method_missing(n, *a) = [:q, n]
end
p Q.send(:sprintf, "%d", 3)

class Plain; end
p Plain.send(:format, "%d", 4)
