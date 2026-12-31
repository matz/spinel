class Kw
  define_method(:call_it, Kernel.instance_method(:send))
  define_method(:call_pub, Kernel.instance_method(:public_send))
  define_method(:twin, Kernel.instance_method(:clone))
  define_method(:copy, Kernel.instance_method(:dup))

  def key(x, k: 0) = [x, k]
  def rest(*r, **kw) = [r, kw]
end
w = Kw.new
p w.call_it(:key, 1, k: 2), w.call_pub(:key, 1, k: 2)
p w.call_it(:rest, {k: 1}), w.call_pub(:rest, k: 1), w.call_it(:rest, **{})
p w.call_it(%w[re st].join, 4)
%i[call_it call_pub].each do |m|
  p w.method(m).arity
  begin
    w.send(m)
  rescue ArgumentError => e
    p e.message
  end
end
f = Kw.new.freeze
p f.twin.frozen?, f.twin(freeze: false).frozen?, f.twin(freeze: nil).frozen?
p w.twin(freeze: true).frozen?
p w.method(:twin).arity, w.method(:copy).arity
begin
  f.twin(1)
rescue ArgumentError => e
  p e.message
end
begin
  f.copy(1)
rescue ArgumentError => e
  p e.message
end

class Args
  define_method(:t, Kernel.instance_method(:tap))
  define_method(:th, Kernel.instance_method(:then))
  define_method(:show, Kernel.instance_method(:display))

  def to_s = "args"
end
q = Args.new
p q.method(:t).arity, q.method(:th).arity, q.method(:show).arity
%i[t th].each do |m|
  q.send(m, 1) { }
rescue ArgumentError => e
  p e.message
end
q.show
puts
