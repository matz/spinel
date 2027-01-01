# an alias of the class's own def under the name of a prepended module's
# method is the method that module's super reaches
module Q
  def go(x = 1) = [:q, super]
  def to_s = "q" + super
  def initialize_copy(o)
    super
    @v = [:q, @v]
  end
end
class K
  prepend Q
  attr_accessor :v
  def set(x = 2) = [:set, x]
  def str = "k"
  def cp(o) = @v = [:cp, o.v]
  alias go set
  alias_method :to_s, :str
  alias initialize_copy cp
end
class S < K
  def go(x = 4) = [:s, super]
end
k = K.new
p k.go, k.go(5), k.set, "#{k}", [k].map(&:go), k.send(:go, 9)
p S.new.go, k.method(:go).owner
k.v = 1
p k.dup.v, k.clone.v, k.v

# a prepend that may not run
module I
  def initialize(x)
    super
    @v = [:i, @v]
  end
end
class A
  prepend I if ARGV.empty?
  attr_reader :v
  def set(x) = @v = x
  alias initialize set
end
class B
  prepend I unless ARGV.empty?
  attr_reader :v
  def set(x) = @v = x
  alias initialize set
end
class C < A
end
p A.new(1).v, B.new(2).v, C.new(3).v
