# nil.method(:name) is a Method of NilClass's own method, or of the one
# NilClass inherits, called on nil.
m = nil.method(:to_s)
p m, m.owner, m.arity, m.name, m.receiver, m.call
p nil.method(:inspect).call, nil.method(:to_a).call, nil.method(:to_h).call
p nil.method(:to_i).call, nil.method(:to_f).call, nil.method(:to_r).call
p nil.method(:&).call(true), nil.method(:|).call(1), nil.method(:^).call(nil)
p nil.method(:nil?).call, nil.method(:==).call(nil), nil.method(:=~).call(1)
p nil.method(:to_a).parameters, nil.method(:&).parameters, nil.method(:&)
p [1, 2].map(&nil.method(:&))
p true.method(:to_s), true.method(:&)

class Box
  def to_s = 42
end
[Box.new, nil].each { |e| p e.method(:to_s).call }
def y = yield
p y { nil }.method(:to_s).call
p y { nil }.method(:inspect).owner
begin
  nil.method(:nope)
rescue NameError => e
  p e.class
end
