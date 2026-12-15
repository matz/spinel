# A lambda an instance variable holds takes the arguments of every call
# that can run it: a method of a class runs on its subclasses' instances, so
# an `@cb.call(x)` in a superclass's method runs the lambda a subclass's
# method wrote, and a subclass's call runs what the superclass wrote. With
# only the call's own class looked at, the parameter kept the Integer
# default and read a String argument's pointer as an Integer.

# write in Base, call in Sub (the reverse direction)
class Base
  def arm_base = @cb = ->(v) { "base got #{v.inspect}" }
end
class Sub < Base
  def run(v) = @cb.call(v)
  def via_local(v) = (cb = @cb; cb.call(v))
  def other_local = (cb = ->(n) { n + 1 }; cb.call(41))
end
s = Sub.new
s.arm_base
puts s.run("str")
puts s.run([1, 2])
puts s.via_local("local"), s.other_local

# siblings: each has its own lambda and call
class A0; end
class A1 < A0
  def set = @f = ->(x) { "a1 #{x.inspect}" }
  def go(x) = @f.call(x)
end
class A2 < A0
  def set = @f = ->(x) { "a2 #{x + 1}" }
  def go(x) = @f.call(x)
end
a1 = A1.new; a1.set; puts a1.go("s")
a2 = A2.new; a2.set; puts a2.go(41)

# a dispatcher: lambdas from both classes in one ivar, called from Base with a boxed key
class Ed
  def initialize = @wp = nil
  def feed(key, sym) = @wp ? @wp.call(key, sym) : nil
  def base_wait = @wp = ->(k, s) { @wp = nil; puts "base #{k.inspect} #{s.inspect}" }
end
class Vim < Ed
  def reg_prefix
    @wp = lambda do |k, _sym|
      @wp = nil
      ch = k.is_a?(Integer) ? k.chr : k.to_s
      puts "reg #{ch}" if ch =~ /\A[a-z]\z/
    end
  end
  def replace(count)
    @wp = lambda do |k, _sym|
      @wp = nil
      puts "replace #{k * count}"
    end
  end
end
v = Vim.new
keys = ["a", :x, 97, nil]
v.base_wait; v.feed(keys[0], :ed_insert)
v.reg_prefix; v.feed(keys[0], :vi_add)
v.reg_prefix; v.feed("q", nil)
v.replace(3); v.feed("z", :ed_insert)
v.reg_prefix; v.feed(keys[2], nil)
