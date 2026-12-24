# a one? of a subclass, reached by a computed send on self, is the subclass's
class Base
  def run(n, a) = public_send(n, a) { |x| x > 1 }
  def run_send(n, a) = send(n, a) { |x| x > 1 }
end
class Yields < Base
  def one?(t) = yield(t)
end
class Calls < Base
  def one?(t, &b) = b.call(t)
end
class Plain < Base
  def one?(t) = [:plain, t]
end

[Yields, Calls, Plain].each do |k|
  o = k.new
  p o.run("one?", 2), o.run(:one?, 0), o.run_send("one?", 2)
end
p [1, 2, 3].one?(2), [1, 2, 3].public_send("one?", 2)
