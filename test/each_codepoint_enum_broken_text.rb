# The Enumerator of each_codepoint over broken UTF-8 gives the codepoints ahead of the broken bytes, then raises.
def t(n)
  p [n, yield]
rescue => e
  p [n, e.class, e.message]
end
s = "abあ\xE3z"
t(:block) { r = []; begin; s.each_codepoint { |c| r << c }; rescue ArgumentError => e; r << e.message; end; r }
t(:next) { e = s.each_codepoint; [e.next, e.next, e.next, (e.next rescue $!.class)] }
t(:first) { s.each_codepoint.first }
t(:first2) { s.each_codepoint.first(2) }
t(:take) { s.each_codepoint.take(3) }
t(:take4) { s.each_codepoint.take(4) }
t(:find) { s.each_codepoint.find { |c| c == 98 } }
t(:with_index) { r = []; begin; s.each_codepoint.with_index { |c, i| r << [c, i] }; rescue ArgumentError; r << :raised; end; r }
t(:each) { r = []; begin; s.each_codepoint.each { |c| r << c }; rescue ArgumentError; r << :raised; end; r }
t(:include) { s.each_codepoint.include?(97) }
t(:lazy) { s.each_codepoint.lazy.map { |c| c + 1 }.first(2) }
t(:size) { s.each_codepoint.size }
t(:to_a) { s.each_codepoint.to_a }
t(:codepoints) { s.codepoints }
t(:any) { s.each_codepoint.any? { |c| c == 97 } }
t(:each_with_index) { r = []; begin; s.each_codepoint.each_with_index { |c, i| r << c + i }; rescue ArgumentError; r << :raised; end; r }
t(:peek) { e = s.each_codepoint; [e.peek, e.next] }
t(:ok) { "aあ".each_codepoint.first(2) }

m = +"ab"
m << "\xE3"
t(:again) { e = s.each_codepoint; r = []; 6.times { r << (e.next rescue :err) }; r }
t(:rewind) { e = s.each_codepoint; e.next; e.next; e.rewind; e.next }
t(:inspect) { s.each_codepoint }
t(:inspect_h) { m.each_codepoint }
t(:slice) { r = []; begin; s.each_codepoint.each_slice(2) { |x| r << x }; rescue ArgumentError; r << :raised; end; r }
t(:cons) { r = []; begin; s.each_codepoint.each_cons(2) { |x| r << x }; rescue ArgumentError; r << :raised; end; r }
t(:slice_first) { s.each_codepoint.each_slice(2).first }
t(:wi_first) { s.each_codepoint.with_index(1).first(2) }
t(:wi_size) { s.each_codepoint.with_index(1).size }
t(:slice_size) { s.each_codepoint.each_slice(2).size }
t(:mut) { e = m.each_codepoint; a = (e.to_a rescue :err); m.replace("xyz"); [a, e.size, e.to_a, e.first] }
t(:mut2) { m.replace("a\xE3"); e = m.each_codepoint; n = e.size; m << "bc"; [n, e.size, e.first] }
t(:zip) { [1, 2].zip(s.each_codepoint) }
t(:each_ans) { e = m.each_codepoint; m.replace("ok"); e.each { }.equal?(m) }
t(:dup) { e = s.each_codepoint; f = e.dup; [e.next, f.next, f.next] }
t(:reduce) { s.each_codepoint.reduce(:+) }
t(:inject_stop) { s.each_codepoint.each_with_object([]) { |c, a| a << c; break a if a.size == 2 } }
t(:take_while) { s.each_codepoint.take_while { |c| c < 200 } }
t(:lazy_sel) { s.each_codepoint.lazy.select(&:even?).first(1) }
t(:map) { s.each_codepoint.map { |c| c } }
t(:plus) { (s.each_codepoint + [1]).first(3) }
t(:empty_ok) { "\xE3".each_codepoint.first }
t(:loop) { e = s.each_codepoint; r = []; begin; loop { r << e.next }; rescue ArgumentError; r << :raised; end; r }
t(:bin) { s.b.each_codepoint.to_a }

r = []
begin
  s.each_codepoint.with_index(3) { |c, i| r << [c, i] }
rescue ArgumentError
  r << :raised
end
p r
t = "aあ"
p t.each_codepoint.with_index { |c, i| r << c + i }
p t.each_codepoint.with_index(1).to_a, t.each_codepoint.with_index.map { |c, i| c * i }
p t.each_codepoint.with_index { |c, i| break c if i == 1 }
p t.each_codepoint.with_index.size
def f(x) = x.each_codepoint.with_index.to_h { |c, i| [i, c] }
p f("xyz"), f(+"ab")
p "héy".each_codepoint.with_index.select { |c, i| c < 200 || i > 5 }
u = +"ab"
u.each_codepoint.with_index { |c, i| u << "z" if i == 0; r << c }
p u, r.last(3)
p t.each_codepoint.with_index.with_object([]) { |(c, i), m| m << i }
