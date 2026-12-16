# A method_missing forwarding by public_send(name, ...) is given only the
# names its callers hand it: the calls that miss on its class, and an explicit
# call or super. Its send takes an arm per such name, not per name the program
# spells: Other#scale, named by a literal but never missed on Fwd, kept its
# Integer parameter where the arm of every name had bound it untyped.
class Target
  def hello(x) = "hello #{x}"
  def add(a, b) = a + b
end
class Other
  def scale(v) = v * 2
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    @t.public_send(name, *args, &blk)
  end
  def respond_to_missing?(n, p = false) = true
end
class Loud < Fwd
  def method_missing(name, *args, &blk)
    return super(:hello, *args) if name == :shout
    super
  end
end
t = [Target.new, Other.new][ARGV.size]
f = Fwd.new(t)
p f.hello(1)
p f.add(2, 3)
p f.method_missing(:hello, 4)
p Loud.new(Target.new).shout(5)
p Loud.new(Target.new).add(6, 7)
p Other.new.scale(4)
p [:scale, :unused_name].size
begin
  f.missing_everywhere
rescue NoMethodError => e
  p e.class
end
