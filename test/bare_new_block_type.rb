# A bare `new` with a block in a class method: the block's value is what the
# initialize's yield answers, of whatever type, and in a subclass's too.
class Base
  attr_reader :v
  def self.str(a) = new(a) { "s" }
  def self.sym(a) = new(a) { :x }
  class << self
    def flt(a) = new(a) { |q| q + 0.5 }
    def fwd(a, &b) = new(a, &b)
  end
  def initialize(x) = @v = [x, yield(x)]
end
class Own < Base
  def initialize(x) = @v = [:own, x, yield(x)]
end
class Plain < Base; end
[Base, Own, Plain].each do |k|
  p k.str(1).v, k.sym(2).v, k.flt(3).v, k.fwd(4) { [5] }.v, k.fwd(4) { nil }.v
end

# the one block of the program
class One
  attr_reader :v
  def self.make(a) = new(a) { "only" + a.to_s }
  def initialize(x)
    @v = yield
  end
end
puts One.make(1).v.upcase

# a factory a subclass has its own of never runs the subclass's initialize
class Kept
  attr_reader :v
  def initialize = @v = [0, yield]
  def self.make = new { 7 }
end
class Other < Kept
  def initialize = @v = [1, yield]
  def self.make = :own
end
p Kept.make.v, Other.make, Other.new { :child }.v

# nor does one run on another class the initialize of the class it is written in
class Host
  attr_reader :v
  def initialize = @v = [1, yield]
  def self.run = One.instance_eval { new(1) { "7" } }
end
p Host.run.v, Host.new { :host }.v
