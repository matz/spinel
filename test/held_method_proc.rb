# A boxed class captures the proc form of a yielding method. Both ways
# of binding the stored method must recognise that same function.
class Worker
  def apply(x) = yield(x + 3)
  def plain = :plain
end

klass = nil
[Worker].each { |k| klass = k }
method = [klass.instance_method(:apply), 1][0]
p method.bind_call(Worker.new, 2) { |i| i * 2 }
p method.bind(Worker.new).call(4) { |i| i + 1 }
plain = [klass.instance_method(:plain), 1][0]
p plain.bind_call(Worker.new)
