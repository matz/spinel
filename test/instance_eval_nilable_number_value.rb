# An instance_eval or instance_exec block whose value is a call of the
# receiver's method answering an Integer, a Float or nil, or an ivar that
# is a String in one class and an Integer in another, builds and answers it.
class Box
  def v = (ARGV.empty? ? 1 : nil)
  def f = (ARGV.empty? ? 1.5 : nil)
  def n = (ARGV.empty? ? nil : 3)
end
p Box.new.instance_eval { v }
p Box.new.instance_eval { f }
p Box.new.instance_exec { v + 2 }
p Box.new.instance_eval { v + 2 }
p Box.new.instance_eval { n }
class C
  def initialize; @v = 1 if ARGV.size < 100; end
  def v = @v
end
p C.new.instance_eval { v + 2 }
p C.new.instance_eval { v }
def top_v = 5
p Box.new.instance_eval { top_v }
def m(o) = o.instance_eval { v }
p m(Box.new)
class A2
  def initialize(w) = @w = w
end
class B2
  def initialize(w) = @w = w
end
x = [A2.new("s"), B2.new(1)][0]
p x.instance_eval { @w }
y = [A2.new("s"), B2.new(1)][1]
p y.instance_eval { @w }
z = [A2.new("s"), B2.new(nil)][1]
p z.instance_eval { @w }
