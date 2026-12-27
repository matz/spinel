# The NoMethodError of a missing call given a block keeps the call's arguments, keywords and splats among them
class B
  def a1(&b) = nope(1, k: 2, &b)
  def a2(*a, &b) = nope(*a, &b)
  def a3(*a, &b) = nope(0, *a, 9, k: 1, &b)
  def a4(**o, &b) = nope(**o, &b)
  def a5(&b) = nope("s" + b.class.to_s, &b)
  def a7(*, **, &) = nope(*, **, &)
  def n1 = nope(1, k: 2)
  def n2(*a) = nope(*a)
  def n3(*a) = nope(0, *a, 9, k: 1)
  def n4(**o) = nope(**o)
end
def try(l)
  yield
rescue NoMethodError => e
  p [l, e.name, e.args, e.receiver.class]
end
b = B.new
try(:a1) { b.a1 { 1 } }
try(:a2) { b.a2(1, "x") { 1 } }
try(:a3) { b.a3(1, 2) { 1 } }
try(:a4) { b.a4(k: 1) { 1 } }
try(:a4e) { b.a4 { 1 } }
try(:a5) { b.a5 { 1 } }
try(:a7) { b.a7(1, k: 2) { 1 } }
try(:n1) { b.n1 }
try(:n2) { b.n2(1, "x") }
try(:n3) { b.n3(1, 2) }
try(:n4) { b.n4(k: 1) }
try(:n4e) { b.n4 }
$log = []
def t(x) = ($log << x; x)
class O
  def o1 = nope(t(1), *t([2, 3]), k: t(4), &t(proc { 1 }))
  def o2 = nope(*t([5]), &t(6))
  def o3 = self.nope(*t([7]), k: 8) { t(9) }
  def o4 = nope(*t([10])) { t(11) }
  def o5 = nope(k: t(12)) { t(13) }
end
o = O.new
%i[o1 o2 o3 o4 o5].each do |m|
  case m
  when :o1 then o.o1
  when :o2 then o.o2
  when :o3 then o.o3
  when :o4 then o.o4
  else o.o5
  end
rescue NoMethodError, TypeError => e
  p [m, e.class, e.is_a?(NoMethodError) ? e.args : e.message]
end
p $log.map { |x| x.is_a?(Proc) ? :proc : x }
x = Object.new
try(:x) { x.zork(1, *[2], k: 3) { 4 } }
