class PassThrough
  def read(value) = value
  def key(value:) = value
end

obj = PassThrough.new
def maybe(n) = n > 0 ? nil : 3.5
m = PassThrough.instance_method(:read)
p m.bind_call(obj, [2.5].first)
p m.bind_call(obj, maybe(1))
p m.bind_call(obj, maybe(0))
p obj.method(:read).unbind.bind_call(obj, maybe(1))
kw = PassThrough.instance_method(:key)
p kw.bind_call(obj, value: maybe(1))
p kw.bind_call(obj, value: maybe(0))

# A boxed receiver selects the owner check and a temporary result slot.
mixed = [obj, Object.new]
p m.bind_call(mixed.first, maybe(1))
p m.bind_call(mixed.first, maybe(0))
begin
  p m.bind_call(mixed.last, maybe(1))
rescue TypeError => e
  p e.class
end

class Sink
  def discard(x) = nil
end
p Sink.instance_method(:discard).bind_call([Sink.new, Object.new].first, 1)
