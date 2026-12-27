def show(label)
  p [label, yield]
rescue => e
  p [label, e.class, e.message]
end

def fmax(r, *a, &b) = r.max(*a, &b)
def fmin(r, *a, &b) = r.min(*a, &b)

p (..1).method(:max).call(2)
p (...1).method(:max).call(2)
p (1..).method(:min).call(2)
show("method min beginless") { (..1).method(:min).call(2) }
show("method max endless") { (1..).method(:max).call(2) }
p [..1][0].max(2)
p [1..][0].min(2)
show("boxed min beginless") { [..1][0].min(0) }
show("boxed max endless") { [1..][0].max(0) }
p fmax(..1, 2)
p fmin(1.., 2)
show("forwarded max cmp") { fmax(..1, 2) { |x, y| x <=> y } }
show("forwarded min cmp") { fmin(1.., 2) { |x, y| x <=> y } }
show("forwarded max neg cmp") { fmax(..1, -1) { |x, y| x <=> y } }
show("forwarded max neg") { fmax(..1, -1) }
p fmax([3, 1, 2], 2)
p fmax([3, 1, 2], 2) { |x, y| y <=> x }
show("boxed float max") { [..1.0][0].max(2) }
show("boxed float min") { [1.0..][0].min(2) }
show("boxed str min beginless") { [.."e"][0].min(2) }
p ["a"..][0].min(2)
show("boxed str max endless") { ["a"..][0].max(2) }
