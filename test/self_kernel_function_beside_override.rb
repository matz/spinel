# self.puts(x) in a method whose class has no puts of its own, while a subclass defines one: Kernel's function on the
# class's instances, the subclass's method on its own.
class C
  def go = self.puts("z")
  def bare = puts("b")
  def safe(x) = self&.puts(x)
  def fmt = self.format("%03d", 7)
  def lines(a) = a.each { |x| self.puts(x) }
  def out(*a) = self.printf("%s-%s\n", *a)
  def int(s) = self.Integer(s)
  def fail_with(m) = self.raise(ArgumentError, m)
end

class D < C
  def puts(x) = p([:own, x])
  def format(*a) = [:own, a]
  def printf(f, *a) = p([f, a])
  def Integer(s) = [:int, s]
  def raise(*a) = p([:raised, a])
end

# its own puts is private: self.puts reaches it
class E < C
  private

  def puts(x) = p([:private, x])
end

class F < D
end

[C, D, E, F].each do |k|
  o = k.new
  p k
  o.go
  o.bare
  o.safe("s")
  p o.fmt
  o.lines([1, "2"])
  o.out(:a, :b)
  p o.int("12")
  begin
    o.fail_with("m")
  rescue ArgumentError => e
    p e
  end
end

# a method that returns what the call does
class G
  def val = self.puts("v")
end

class H < G
  def puts(x) = x * 2
end
p G.new.val, H.new.val

# a block whose self another object is, in a program where some class defines puts
class Q
end
Q.new.instance_eval { self.puts "in" }

# one set of objects through a module
module M
  def say = self.print("m\n")
end

class I
  include M
end

class J
  include M

  def print(x) = p([:j, x])
end
[I.new, J.new].each(&:say)

# in a block that instance_eval or instance_exec runs on self
class Base
  def evaled = instance_eval { self.puts("e") }
  def execed = instance_exec(1) { |i| self.puts("x#{i}") }
end
class Own < Base
  def puts(x) = p([:own, x])
end
Own.new.evaled
Own.new.execed

# in a method that a module brings
module Says
  def says(x) = self.puts(x)
end
class Plain
  include Says
end
class Plainer < Plain
  def puts(x) = p([:own, x])
end
Plainer.new.says("m")
