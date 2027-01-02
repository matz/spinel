# A send of :loop without a block is Kernel#loop's Enumerator, on any receiver.
x = [3, "a"].first
p x.send(:loop).class
e = "s".send(:loop)
p e.first(2)

def run(v, n) = v.send(n)
%w[size loop].each { |n| p run([1, 2], n).class }
p run(Kernel, "loop").class
p [Kernel, String].map { |k| k.name }
p((x ? Kernel.loop : x.send(:loop)).class)
