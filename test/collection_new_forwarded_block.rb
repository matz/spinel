# A method's own block handed on to Hash.new and Array.new beside other arguments, with and without one given.
def a_aa(*r, &b)
  x = b
  Hash.new(*r, &b)
end
p a_aa(3)[1], a_aa { |h, i| i }[3]
def a_bb(n, &b) = Hash.new(n, &b)
p a_bb(3)[1]
def a_cc(n, &b) = Array.new(n, &b)
p a_cc(3), a_cc(2) { |i| i }
def a_dd(*r, &b) = Array.new(*r, &b)
p a_dd(3)
def a_ee(*r, &b) = Hash.new(*r, &b)
p((a_ee(3) { |i| i } rescue $!.message))
b = nil
r = [3]
p Hash.new(*r, &b)[1], Array.new(*r, &b)
b = proc { |*x| 7 }
p Array.new(*r, &b), Hash.new(*[], &b)[1]
class Kgg
  def a(n, &) = Hash.new(n, &)
  def b(&) = Hash.new(&)
  def c(*, &) = Hash.new(*, &)
  def d(*, **, &) = Hash.new(*, **, &)
end
k = Kgg.new
p k.a(3)[1], k.b { |h, i| i }[4], k.c(4)[0], k.c { |h, i| i }[5], k.d(6)[0], k.d(capacity: 3)[1], k.d { |h, i| i }[7]
m = [:a, :b][ARGV.size]
p k.send(m, 8)[0]
p((k.a(1) { } rescue $!.message))
def a_hh(n, &b)
  h = Hash.new(n, &b)
  h[:x] += 1
  h
end
p a_hh(3), a_hh(0)[:y]
def s_hh(&b) = Hash.new(print("x"), &b)
p s_hh[1]
def a_ii(...) = Hash.new(...)
def b_ii(...) = Array.new(...)
p a_ii(3)[1], a_ii { |h, i| i }[3], b_ii(2), b_ii(2, 0), b_ii(2) { |i| i }
def s_jj(...) = String.new(...)
p s_jj("a"), s_jj, s_jj("b", capacity: 3), s_jj("c").encoding
def t_jj(x, ...) = [x, Array.new(...)]
p t_jj(1), t_jj(1, 2), t_jj(1, 2, 3), t_jj(1, 2) { |i| i }
class Kkk
  def mk(...)
    h = Hash.new(...)
    h[:a] += 1 if h.default
    h
  end
end
p Kkk.new.mk(4), Kkk.new.mk, Kkk.new.mk(0)[:zz]
def a_ll(*r, &b) = Hash.new(*r, &b)
p a_ll(3)[1], a_ll { |h, i| i }[3]
def a_mm(*r, **k, &b) = Hash.new(*r, **k, &b)
p a_mm(3)[1]
def a_nn(*r, &b) = Array.new(*r, &b)
p a_nn(3), a_nn(2) { |i| i }
