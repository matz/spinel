# The block a spliced method is given is its caller's code, in an instance_eval
# block too: handed on by super as a Proc, and in its parameters' defaults.
class Host
  def initialize(l) = @label = l
  def name = "host #{@label}"
  def run = yield
  def two = yield(1)
end
class Base
  def self.capture(&block) = block
  def keep(&b) = b
  def kw(k: 1, &b) = b
end
class Wrap < Base
  def self.capture
    yield
    super()
  end
  def initialize = @label = :wrap
  def keep
    yield
    super
  end
  def kw(k: 2)
    yield
    super(k: 3)
  end
  def run2 = yield(2)
end
a = Host.new(7)
b = Host.new(8)
w = Wrap.new
a.instance_eval do
  p Wrap.capture { @label }.call
  p w.keep { [@label, name] }.call
  p w.kw { name }.call
  b.run { |read = -> { @label }| p read.call }
  b.run { |read = -> { name }, k: -> { @label }| p read.call, k.call }
  w.run2 { |x, y = @label, z = name| p [x, y, z] }
  b.instance_eval { w.run2 { |x, y = -> { name }| p [x, y.call] } }
end
class Host
  def go(w) = w.run2 { |x, y = -> { @label }| [x, y.call] }
end
p a.go(w)
p a.instance_exec(w) { |v| v.keep { name } }.call
