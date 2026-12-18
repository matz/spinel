# A class def's super reaches the module's own method of the name first, and the method the module got from a
# later include behind it. A removal by send in another class leaves the def's super as it is.
class Root; def m; :root; end; end
module Dep; def m; :dep; end; end
module M; def m; [:m, super]; end; end
x = 1
module M; include Dep; end
class C < Root
  include M
  def m; [:own, super]; end
end
p C.new.m, x

module Dep2; def n; :dep2; end; end
module M2; def n; [:m2, super]; end; end
class D < Root
  def n0; :n0; end
  include M2
  def n; [:own, super]; end
end
class Root; def n; :root_n; end; end
p D.new.n
module M2; include Dep2; end
p D.new.n

module Dep3; def q; :dep3; end; end
module M3; def q; :m3; end; end
module M3; include Dep3; end
class E < Root
  include M3
  def q; [:own, super]; end
end
p E.new.q

module Dep4; def r; :dep4; end; end
module M4; end
class F < Root
  include M4
  def r; [:own, super]; end
end
class Root; def r; :root_r; end; end
class Other; def z; 1; end; end
class Other; send(:remove_method, :z); end
p F.new.r
module M4; include Dep4; end
p F.new.r
