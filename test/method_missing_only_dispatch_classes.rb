# A method_missing whose object reaches no builtin: each call the hook answers
# hands it its arguments, whose methods it calls later.
class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
end

class C
  def tagged = 3
end

class Recorder
  def initialize = @log = []

  def method_missing(name, *args)
    @log << args[0]
    nil
  end

  def respond_to_missing?(name, all = false) = true
  def log = @log.map { |x| x.tagged }
end

r = Recorder.new
r.bar(C.new)
r.foo(B.new)
r.baz(A.new)
p r.log

# the hook answers a call on implicit self
class Forwarder < Recorder
  def one(x) = zork(x)
  def two(x) = send(:other, x)
end

f = Forwarder.new
f.one(C.new)
f.two(B.new)
p f.log

# ... from a class whose subclasses alone have the hook
class Base
  def one(x) = hooked(x)
end

class First < Base
  def initialize = @log = []
  def method_missing(name, *args) = @log << args[0]
  def respond_to_missing?(name, all = false) = true
  def log = @log.map { |x| x.tagged }
end

class Second < Base
  def initialize = @seen = []
  def method_missing(name, *args) = @seen << args[0]
  def respond_to_missing?(name, all = false) = true
  def seen = @seen.map { |x| x.tagged }
end

a = First.new
b = Second.new
a.one(B.new)
b.one(C.new)
p a.log, b.seen

# ... from a block run under the object
class Config
  def initialize = @log = []
  def method_missing(name, *args) = @log << args[0]
  def respond_to_missing?(name, all = false) = true
  def log = @log.map { |x| x.tagged }
  def cfg(&b) = instance_eval(&b)
end

c = Config.new
c.cfg { host C.new }
p c.log
