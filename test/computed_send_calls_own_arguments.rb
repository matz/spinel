# The calls a computed send may make read its arguments each on its own: a splat or keywords held ahead of a
# block's conversion for one of them are the others' too.
class Conv
  def to_proc = proc { |z| [:conv, z] }
end
class Takes
  def one(*a, **k) = [a, k, yield(1)]
  def two(*a, **k) = [a, k, yield(2)]
end
class Any
  def method_missing(n, *a, **k, &b) = [n, a, k, b&.call(7)]
end
def l(x) = x
NEXT = proc { |z| z.succ }
x = proc { |z| z }

2.times do |i|
  n = %i[one two][i]
  [Conv.new, x, :to_s].each { |t| p Takes.new.send(n, *l([4]), *l([1]), &t) }
  [Takes.new, nil].each { |r| p((r.send(n, *l([4]), *l([1]), k: l(3), &x) rescue $!.class)) }
  p Takes.new.send(n, *[], &NEXT), Takes.new.send(n, 0, *l([2]), **l({ k: 1 }), &(x))
end

# an object with a method_missing gets them as they are written
[Any.new].each do |r|
  %i[each_char each_slice step].each do |n|
    p r.send(n, *l([4]), *l(["w"]), &x), r.send(n, *[], &x), r.public_send(n, *l([1]), *[3], &NEXT)
    [Conv.new, x].each { |t| p r.send(n, *l([4]), *l([5]), &t) }
  end
end
[[], [[1, 2]]].each { |r| %i[gsub match].each { |n| p((r.send(n, *l([]), &x) rescue $!.class)) } }
