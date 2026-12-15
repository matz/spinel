# tr! and tr_s! answer the receiver when a character of the set is found,
# even where it maps to itself; nil only when none is. delete! and
# squeeze! answer nil when nothing is removed.
p (+"abc").tr!("a", "a"), (+"abc").tr!("a-c", "a-c"), (+"abc").tr_s!("a", "a")
p (+"abc").tr!("x", "y"), (+"abc").tr_s!("x", "y"), (+"").tr!("a", "a")
p (+"aab").tr_s!("a", "a"), (+"aaa").tr!("^a", "a"), (+"abc").tr!("^a", "z")
p (+"日本").tr!("日", "日"), (+"日本").tr_s!("本", "本"), (+"日本").tr!("x", "x")
p (+"abc").tr!("a", ""), (+"abc").tr!("x", ""), (+"abc").delete!("x"), (+"aab").squeeze!("b")
s = +"hello"
t = s
p s.tr!("l", "l"), t.equal?(s)
s.tr_s!("o", "o") or puts "nil"
class H; attr_accessor :v; end
h = H.new
h.v = +"abc"
p h.v.tr!("b", "b"), h.v.tr_s!("z", "z")
xs = [+"abc", :sym, 1]
v = xs[0]
p v.tr!("a", "a"), v.tr_s!("c", "c"), v.tr!("z", "z")
