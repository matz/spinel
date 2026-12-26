# the arguments of a missing name called on an exception run once and in their order
class StandardError; def method_missing(n, *a, **k) = [n, a, k]; end
def t(v) = v
e = StandardError.new("x")
v = 1; p e.zork(v, (v = 7; t(v)))
v = 1; p e.zork("s#{v}", (v = 7; t(v)))
v = 1; p e.zork([v], (v = 7; t(v)))
v = 1; p e.zork(k: v, j: (v = 7; t(v)))
v = 1; p e.zork((v = 9; v), t(v))
l = [1, 2]; p e.zork(*l, l.push(9).size)
v = 1; p e.zork(v, v = 3, v)
v = 1; p e.zork(v + 1, v, (v = 5), "a", :b, nil)
v = 1; p e.zork({ v => v }, v += 1, v)
f = e; p f.zork((f = nil; 3), f)
h = { a: 1 }; p e.zork(**h, b: (h = { z: 1 }; t(4)))
v = 1; p e.zork(v ? v : 0, -> { v }.call, (v = nil; t(8)))
class Ea < Exception; def method_missing(n, *a) = [n, a]; end
class Eb < Exception; end
[Ea, Eb].each do |c|
  begin; raise c, "m"
  rescue Exception => x
    v = 1; p((x.zork(v, (v = 7; t(v))) rescue [$!.class, $!.name, $!.args]))
    v = 1; p((x.zork([v], "a#{v}", (v = 7; t(v))) rescue $!.args))
    l = [1]; p((x.zork(*l, l.push(9).size) rescue $!.args))
  end
end
