# The names a forwarding method_missing's send takes are those its callers
# hand it, but a name no literal call spells may reach it three ways, and
# each keeps the program's names as the send's arms: a Method captured by
# a String name, a default for the name parameter, and a bare super from a
# method_missing that assigned its name first.
class Target
  def hello(x = 0) = "hello #{x}"
  def other(x = 0) = "other #{x}"
  def third(x = 0) = "third #{x}"
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    @t.public_send(name, *args, &blk)
  end
  def respond_to_missing?(n, p = false) = true
end
class Dflt
  def initialize(t) = @t = t
  def method_missing(name = :other, *args)
    @t.public_send(name, *args)
  end
  def respond_to_missing?(n, p = false) = true
end
class Renamer < Fwd
  def method_missing(name, *args, &blk)
    name = :third if name == :alias_of_third
    super
  end
end
f = Fwd.new(Target.new)
p f.hello(1)
p f.method("method_missing").call(:other, 2)
d = Dflt.new(Target.new)
p d.hello(3)
p d.method_missing
p Renamer.new(Target.new).alias_of_third(4)
p f.method("method_" + "missing").call(:third, 5)
