# An undef of a Kernel function's name on a class's singleton side (its own,
# or a superclass's) takes the name away from the class: a send of it reaches
# the class's method_missing, as CRuby's lookup stops at the undef. A send that
# runs before the undef still reaches Kernel's function, and a module's undef
# of the name leaves a class that does not extend the module alone.
module Gone
  def format(*) = :gone
  undef format
end
class K
  def self.method_missing(n, *a) = [:mm, n, a]
end
p K.send(:format, "%d", 0)
class K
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

class Plain
  def self.method_missing(n, *a) = [:plain, n]
end
p Plain.send(:format, "%d", 4)
