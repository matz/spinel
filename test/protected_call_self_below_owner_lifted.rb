# A protected method of a subclass, called from a superclass's method:
# - in a fiber's body, which is lifted to a function of its own, the call
#   raises for a self that is no instance of the subclass, and in a thread's
#   body that reads self it runs for one that is;
# - `o&.m(arg)` on a nil o answers nil without running arg.
$n = 0
def bump = ($n += 1)

class Base
  def in_fiber(o) = Fiber.new { o.items }.resume
  def in_thread(o) = Thread.new { self; o.items }.value
  def safe(o) = o&.grab(bump)
end

class Lazy < Base
  protected
  def items = 42
  def grab(x) = x
end

def row(label)
  r = begin
    yield.inspect
  rescue NoMethodError => e
    e.class
  end
  puts "#{label}: #{r}"
end

row("Base in_fiber") { Base.new.in_fiber(Lazy.new) }
row("Lazy in_thread") { Lazy.new.in_thread(Lazy.new) }
$n = 0; row("Base safe nil") { [Base.new.safe(nil), $n] }
$n = 0; row("Base safe Lazy") { [Base.new.safe(Lazy.new), $n] }
$n = 0; row("Lazy safe nil") { [Lazy.new.safe(nil), $n] }
$n = 0; row("Lazy safe Lazy") { [Lazy.new.safe(Lazy.new), $n] }
