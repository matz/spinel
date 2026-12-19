# A class reopened to include a module after the module's own later include: the method the module got reaches
# the class only once the class's include has run, with or without a def of the class's in front of it.
class Root; def m; :root; end; end
module Dep; def m; :dep; end; end
module M; end
x = 1
module M; include Dep; end
class C < Root
  def m; [:own, super]; end
end
class C1 < C; end
class P < Root; end
p C.new.m, C1.new.m, P.new.m, x
class C; include M; end
class P; include M; end
p C.new.m, C1.new.m, P.new.m

module Dep2; def n; :dep2; end; end
module M2; end
y = 2
module M2; include Dep2; end
class D
  def n; [:own, super]; end
end
begin
  D.new.n
rescue NoMethodError
  puts "no superclass method"
end
class D; include M2; end
p D.new.n

# (the class's include first, the module's after it)
module Dep3; def q; :dep3; end; end
module M3; end
class Root; def q; :root_q; end; end
class E < Root
  def q; [:own, super]; end
end
class E; include M3; end
p E.new.q
module M3; include Dep3; end
p E.new.q

module Dep4; def r(a); [:dep4, a, block_given? ? yield : nil]; end; end
module M4; end
class Root; def r(a); [:root_r, a]; end; end
z = 3
module M4; include Dep4; end
class F < Root
  def r(a); [:own, super(a + 1) { 9 }]; end
end
p F.new.r(1), y, z
if x == 1
  class F; include M4; end
end
p F.new.r(1)
