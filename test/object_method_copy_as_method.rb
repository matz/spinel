# A Method of a copied top-level def, and a send of its name, show the def and run on their own self
def bump(i) = @n = (@n || 0) + i
def pair(a, b = 2, *r, k: 1, &bl) = [@z = a, b, r, k]
class K; def go(i) = bump(i); def pp2 = pair(1); def ms = method(:bump); def sn = send(:bump, 3); end
$m = method(:bump)
p $m, $m.name, $m.arity, $m.receiver.to_s, $m.call(2), $m.parameters, $m.inspect, $m.to_s
h = { a: method(:pair) }
p h[:a], h[:a].name, h[:a].parameters, h[:a].call(1, k: 5)
p K.new.pp2, K.new.go(5)
k = K.new
p k.ms.name, k.ms.call(4), k.go(1), k.sn
p send(:bump, 10), __send__(:bump, 1), self.send(:bump, 1)
def run(f) = f.call(1)
p run(method(:bump)), $m == method(:bump), $m === 3
begin; $m.call; rescue ArgumentError => e; puts e.message; end
begin; send(:bump); rescue ArgumentError => e; puts e.message; end
c = method(:bump) >> ->(x) { x * 2 }
p c.call(1), $m.to_proc.lambda?, $m.curry.call(2)
