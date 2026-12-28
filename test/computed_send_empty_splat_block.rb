# A list that is never filled is still a list: a splat of it beside a block argument to convert gives no argument, on
# an Array and a Hash.
class Kc; def self.to_proc = proc { |*x| x.size > 5 }; end
class Q; def count(*a, **k) = [a, k, yield(1)]; end
def try = p((yield rescue [$!.class, $!.message]))
e = []
%i[count find_index].each do |n|
  [{ 1 => 2 }, [1]].each { |x| [Kc, proc { |a| a == 1 }].each { |t| try { x.send(n, *e, &t) } } }
end
try { Q.new.send(:count, *e, k: 1, &Kc) }
