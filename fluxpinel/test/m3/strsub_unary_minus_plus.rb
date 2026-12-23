# -s, +s and dedup of an instance of a subclass of String keep the class
class Buf < String; end
def s(x) = [x.class, x.frozen?, x, x.encoding]
def t; p yield; rescue Exception => e; p e.class, e.message; end
b = Buf.new("foo")
t { d = -b; [s(d), d.equal?(b), (-b).equal?(d)] }
t { s(+b) << (+b).equal?(b) }
t { b.freeze; [(+b).class, (+b).frozen?, (+b).equal?(b), (-b).class, (-b).equal?(b), (-b).frozen?] }
t { s(Buf.new("q").dedup) }
t { s(-Buf.new("")) }
t { x = Buf.new("z"); x.instance_variable_set(:@a, 1); d = -x; [s(d), d.instance_variables, d.equal?(x)] }
t { y = Buf.new("z").freeze; z = +y; [s(z), z.equal?(y)] }
t { y = Buf.new("é".b).freeze; [s(+y), s(-y)] }
t { c = Class.new(String); [(-c.new("a")).class == c, (+c.new("a").freeze).class == c] }
t { o = +"plain".dup; p o.class; m = "lit"; [(+m).frozen?, (-m.dup).frozen?, (-m.dup).class] }
t { q = "s".dup; def q.hi = 1; d = -q; [d.class, d.frozen?, d.singleton_methods, d.equal?(q)] }
t { q = Buf.new("s"); def q.hi = 1; d = -q; [d.class, d.frozen?, d.singleton_methods, d.equal?(q)] }
t { class Own < String; def -@ = "mine"; end; -Own.new("1") }
