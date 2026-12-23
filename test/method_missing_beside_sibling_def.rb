# A call on implicit self that one subclass answers with a method and another
# with its method_missing: the hook takes the arguments as well.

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

class Base < Recorder
  def go(x) = hook(x)
end

class Plain < Base
  def hook(x) = x.tagged
end

class Hooked < Base
end

p Plain.new.go(A.new)
h = Hooked.new
h.go(C.new)
p h.log
