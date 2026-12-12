# `[]=` and map! on a boxed receiver whose class has neither: CRuby's
# NoMethodError (a String's `[]=` with a Symbol key is its TypeError). The
# boxed stores dropped the write and map! walked a copy, so the program went
# on as though they had run.
S = Struct.new(:a)
xs = [+"str", {k: 1}, (1..3), Time.at(0), [1, 2], S.new(1), proc { 1 }]
def t(label)
  p [label, yield]
rescue TypeError, NoMethodError => e
  p [label, e.class]
end
s = xs[0]
t(:str_sym) { s[:k] = 1; s }
t(:str_str) { s["t"] = "T"; s }
t(:str_int) { s[0] = "Q"; s }
r = xs[2]
t(:range_int) { r[0] = 9; r }
t(:range_sym) { r[:a] = 9; r }
t(:range_str) { r["a"] = 9; r }
t(:range_flt) { r[1.5] = 9; r }
tm = xs[3]
t(:time_int) { tm[0] = 9; 0 }
pr = xs[6]
t(:proc_sym) { pr[:a] = 9; 0 }
h = xs[1]
t(:hash_map) { h.map! { 0 }; h }
t(:range_map) { r.map! { 0 }; r }
t(:str_map) { s.map! { 0 }; s }
a = xs[4]
t(:array_map) { a.map! { |v| v * 2 } }
t(:array_aset) { a[0] = 7; a }
t(:hash_aset) { h[:z] = 2; h[3] = 4; h["s"] = 5; h }
st = xs[5]
t(:struct_aset) { st[:a] = 5; st[0] = 6; st }
