# An object made before its class has an each: the builtin iterators raise
# until the first each is defined, and then run the one that stands.
class Bag
  include Enumerable
end
b = Bag.new
def t
  p yield
rescue NoMethodError => ex
  puts ex.message
end
go = lambda do
  t { b.map { |x| x + 1 } }
  t { b.select { |x| x > 1 } }
  t { b.first }
  t { b.include?(2) }
  t { b.sum }
  t { b.each_slice(2).to_a }
  t { b.to_enum.next }
  t { b.lazy.map { |x| x * 2 }.to_a }
  t { b.sort_by { |x| -x } }
end
go.call
class Bag
  def each
    yield 1
    yield 2
  end
end
go.call
class Bag
  def each
    yield 3
  end
end
go.call

# Forwarded arguments to each are preserved in NoMethodError#args before the
# first each is defined, and reach each once defined.
class FwdBag
  include Enumerable
end
class SubFwdBag < FwdBag
end
fb = FwdBag.new
sb = SubFwdBag.new
def tf
  p yield
rescue NoMethodError => ex
  puts "#{ex.message} args=#{ex.args.inspect}"
end
go_fwd = lambda do
  tf { out = []; fb.each_entry { |x| out << x }; out }
  tf { out = []; fb.each_entry(7) { |x| out << x }; out }
  tf { out = []; fb.each_entry(7, a: 1) { |x| out << x }; out }
  tf { out = []; fb.each_with_index(7) { |x, i| out << [x, i] }; out }
  tf { out = []; fb.each_with_index(7, a: 1) { |x, i| out << [x, i] }; out }
  tf { fb.to_h(7) { |x| [x, x + 1] } }
  tf { fb.to_h(7, a: 1) { |x| [x, x + 1] } }
  tf { fb.to_a(7) }
  tf { fb.to_a(7, a: 1) }
  tf { fb.entries(7) }
  tf { out = []; sb.each_entry(9, b: 2) { |x| out << x }; out }
end
go_fwd.call
class FwdBag
  def each(*args, **kw)
    yield args.size + kw.size
  end
end
go_fwd.call
class FwdBag
  def each(*args, **kw)
    yield((args.size + kw.size) * 10)
  end
end
go_fwd.call
