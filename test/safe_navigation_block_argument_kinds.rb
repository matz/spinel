# recv&.m(&x), x a Proc, nil, a Symbol or an object with a to_proc: past the
# test for nil it is recv.m(&x), method_missing included.
class Missing
  def method_missing(n, *a, **k, &b) = [n, a, k, b && b.call(1)]
  def respond_to_missing?(n, q = false) = false
end
class Conv
  def to_proc = ($runs += 1; proc { |x| [:conv, x] })
end
$runs = 0
def id(v) = v
def mapped(r, b) = id(r)&.map(&b)
def direct(r, b) = r&.map(&b)
def counted(r, b) = id(r)&.first(id(1), &b)
def missing(r, b) = id(r)&.foo(1, k: 2, &b)
def show(l)
  v = yield
  p [l, v.is_a?(Enumerator) ? v.to_a : v]
rescue NoMethodError => e
  puts "#{l} #{e.message.sub(/0x\h+/, "")}"
end
[proc { |x| [x] }, nil, :to_s, Conv.new].each do |b|
  [[1, 2], (1..2), nil, Missing.new].each do |r|
    show(:mapped) { mapped(r, b) }
    show(:direct) { direct(r, b) }
    show(:counted) { counted(r, b) } unless r.is_a?(Range)
    show(:missing) { missing(r, b) }
  end
end
p $runs
