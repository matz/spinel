# A mixin hook that asks the class about a module the class includes later
module Two; def two = 2; end
module Three; include Two; def three = 3; end

module Asks
  def self.included(b)
    p [b, b.include?(Two), b < Two, b.new.is_a?(Two), Two === b.new, b.new.respond_to?(:two), (b.new.two rescue :none)]
  end
  def self.prepended(b) = included(b)
end

class A
  include Asks
  include Two
end
p A.include?(Two), A.new.two

class B
  include Two, Asks
end
p B.include?(Two), B.new.two

class C
  prepend Asks
  include Three
end
p C.include?(Two), C.new.two, C.new.three

class D
  include Two
  include Asks
end
p D.new.two

class P; def two = :p; end
class E < P
  include Asks
  include Two
  def go = two
end
p E.new.go, E.superclass.new.two

# the question asked two methods away, of a boxed object
def tell(x) = p([(case x; when Two then 1; else 0; end), x.is_a?(Two)])
def ask(b) = tell(b.new)
module Far
  class << self
    def note(b) = ask(b)
    alias included note
  end
end

class F
  include Far
  include Two
end
class G
  include Two
end
tell(F.new)
tell(G.new)
tell(3)

module Nest
  class H
    include Asks
    include Three
  end
end
p Nest::H.ancestors.first(4)
