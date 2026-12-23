# A bare super no parent method answers runs the parent's method_missing with
# the method's own parameters.

class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
  def +(other) = other
end

class C
  def tagged = 3
end

class Recorder
  def initialize = @log = []

  def method_missing(name, *args)
    @log << args[0] unless args.empty?
    B.new
  end

  def respond_to_missing?(name, all = false) = true
  def log = @log.map { |x| x.tagged }
end

class Child < Recorder
  def hook(x) = super
  def rest(*a) = super
  def slot=(x)
    super
  end
end

c = Child.new
c.hook(C.new)
c.rest(B.new)
c.slot = A.new
p c.log
