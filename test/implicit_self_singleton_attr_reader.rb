# A receiverless call of a `class << self` attribute reader, in a class method
# or the class body, reads the attribute: ahead of a top-level method of the
# name, and with a splat or a block.
class Engine
  class << self
    attr_reader :val
    attr_accessor :size
    def set = @val = 7
    def go = val
    def lit = val(1)
    def splat(*a) = val(*a)
    def blocked = val { 1 }
    def sized = [size, size(&nil)]
  end

  def self.plain(*a) = val(*a)
end

class Sub < Engine
end

# a def of the name is still the one called
class Own
  class << self
    attr_reader :val
    def val(x = 2) = x
    def go = val
    def with(*a) = val(*a)
  end
end

def val(*a) = 0
def size(...) = 0

[Engine, Sub].each do |k|
  k.set
  k.size = 3
  p k.go, k.splat, k.blocked, k.plain, k.sized
  begin; k.lit; rescue ArgumentError => e; puts e.message; end
  begin; k.splat(1, 2); rescue ArgumentError => e; puts e.message; end
end
p Own.go, Own.with, Own.with(5), val(4)

# another object's instance_eval keeps its own self
def own(*a, &b) = [:top, a.size]
class Other
  @own = 7
  class << self; attr_reader :own; end
  def self.go = 'q'.instance_eval { [own(**{}), own(*[]), own(1) { 2 }] }
end
p Other.go

# a reader the singleton class undefines is method_missing's
def gone(*a) = :top
class Gone
  @gone = 7
  class << self
    attr_reader :gone
    undef gone
    def method_missing(n, *a) = n == :gone ? :mm : super
    def respond_to_missing?(*) = true
    def go = [!gone, gone ? 1 : 2]
  end
end
p Gone.go

# a statement of the `class << self` body asks the singleton class, not A
def body_val(*a) = [:top, a.size]
class Body
  @body_val = 7
  class << self
    attr_reader :body_val
    p body_val, body_val(1)
    [1].each { p body_val }
  end
  p body_val
end
