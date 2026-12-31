# bind_call through a constant, of a method that yields and of a module's method that calls super: the call answers
# what the method of that object's class does, typed after the call was first looked at.
class Calc
  def each2(n) = yield(n, n + 1)
  M = instance_method(:each2)
  def run(n, &b) = M.bind_call(self, n, &b)
  def twice(n) = run(n) { |a, b| [a, b] }
end
def show(x) = x
r = Calc.new.run(3) { |a, b| "#{a}-#{b}" }
p r, show(Calc.new.run(4) { |a, b| [a, b] }), Calc.new.twice(5)
module Added
  def f(x) = super(x) + 1
end
class Base
  def f(x) = x * 2
end
class Host < Base
  include Added
end
class SHost
  def f(x) = "s#{x}"
end
class SHost2 < SHost
  include Added
  def g = 1
end
class Runner
  PL = Added.instance_method(:f)
  def go(x) = PL.bind_call(Host.new, x)
  def keep(x)
    @v = go(x)
    @v
  end
  def v = @v
end
r = Runner.new
r.keep(4)
p r.v, r.go(5), [r.go(6)].map { |z| z + 1 }
