# Numeric#step and Range#step run a block given as &callable, and step, upto and
# downto take a splat's elements beside one
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
o = []
pr = proc { |x| o << x }
t(:int) { o.clear; 1.step(3, &pr); o }
t(:by2) { o.clear; 1.step(5, 2, &pr); o }
t(:fstep) { o.clear; 1.step(3, 0.5, &pr); o }
t(:flim) { o.clear; 1.step(3.5, &pr); o }
t(:float) { o.clear; 1.5.step(3, &pr); o }
t(:kw) { o.clear; 1.step(by: 2, to: 5, &pr); o }
t(:down) { o.clear; 5.step(1, -2, &pr); o }
t(:range) { o.clear; (1..6).step(2, &pr); o }
t(:frange) { o.clear; (1.0..2.0).step(0.5, &pr); o }
t(:poly) { o.clear; [1, 1.5].each { |r| r.step(3, &pr) }; o }
t(:ret) { 1.step(3, &pr) }
def nm(r, &b) = r.step(3, &b)
t(:named) { o.clear; nm(1) { |x| o << x }; nm(1.5) { |x| o << x }; o }
t(:none) { [nm(1).to_a, nm(1.5).to_a] }
def an(r, &) = r.step(4, 2, &)
t(:anon) { o.clear; an(1) { |x| o << x }; o }
f = -> r, &b { r.step(3, &b) }
t(:lam) { o.clear; f.call(1) { |x| o << x }; f.call(1.5) { |x| o << x }; o }
t(:lamnone) { f.call(1).to_a }
t(:meth) { 1.step(2, &method(:puts)) }
nl = [nil, pr][o.size > 99 ? 1 : 0]
t(:nil) { 1.step(3, &nl).to_a }
t(:brk) { o.clear; 1.step(&proc { |x| o << x; raise StopIteration if x == 3 }) rescue o }
s = -> r, *args, &block { r.step(*args, &block) }
out = []
prl = -> x { out << x }
t(:sp_a) { s.call(1, 5, &prl); out }
t(:sp_b) { out.clear; s.call(1, 5, 2, &prl); out }
t(:sp_c) { out.clear; s.call(1.5, 5, 1, &prl); out }
t(:sp_d) { s.call(1, 5, 2).size }
t(:sp_e) { s.call(1, 5).to_a }
t(:sp_f) { s.call(1, 5, "1") {} }
v = -> r, *args, &block { r.upto(*args, &block) }
o4 = []
t(:up_j) { v.call(1, 3) { |x| o4 << x }; o4 }
t(:up_k) { v.call(1, 3).to_a }
def up(r, *args, &block) = r.upto(*args, &block)
o5 = []
t(:up_l) { up(1, 3) { |x| o5 << x }; o5 }
t(:up_m) { up(1, 3).to_a }
def dn(r, *args, &block) = r.downto(*args, &block)
t(:up_n) { dn(3, 1) { |x| o5 << x }; o5 }
