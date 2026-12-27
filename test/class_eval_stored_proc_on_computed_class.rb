# class_eval of a stored Proc on a class read out of a container or answered by a call: the receiver and the
# Proc run once, in order, and a value that is no Module raises NoMethodError
class Base
  def self.note(s) = "#{name}: #{s}"
end
stored = proc { note "stored"; self }
def pick(x) = x ? Base : 3
p pick(true).class_eval(&stored)
begin; pick(false).class_eval(&stored); rescue NoMethodError => e; puts e.message; end
p [Base, []][0].module_eval(&stored)
p [Base, []].first.class_exec(1, &stored)
h = { a: Base, b: 1 }
p h[:a].class_eval(&stored)
$g = [Base, 2][0]
p $g.class_eval(&stored)
p [Base, []][0].class_eval(&proc { note("x") })
a = [stored, 1]
p [Base, []][0].class_eval(&a[0])
n = 0
f = -> { n += 1; [Base, nil][0] }
p f.call.class_eval(&stored), n
def show(k) = k.name
kept = proc { |*a| [show(self), a] }
class A1; end
module B1; end
log = []
pick = ->(i) { log << i; [A1, B1, 5][i] }
hs = [kept]
get = -> { log << :x; hs[0] }
2.times { |i| p pick.(i).class_eval(&get.()) }
2.times { |i| p pick.(i).module_exec(i, :s, &hs[0]) }
begin; pick.(2).class_exec(1, &get.()); rescue NoMethodError => e; puts e.message; end
p log
def m(l, &b) = l.first.class_eval(&b)
p m([A1, 1]) { show(self) }
p m([B1, 1]) { show(self) }
# (a Proc expression that writes the receiver's and the arguments' variables, read ahead of it)
r = [A1, 3][0]
v = 1
got = proc { |*x| [name, x] }
get2 = -> { r = 3; v = 2; got }
p r.class_exec(v, 7, &get2.call), r, v
