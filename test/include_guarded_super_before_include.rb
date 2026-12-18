# A class def's super reaches a method its module gets from a later include only once that include has run:
# before it, the super reaches what the class's superclass has, or finds no method.
class Root; def m; :root; end; end
module Dep; def m; :dep; end; end
module M; end
class C < Root
  include M
  def m; [:own, super]; end
end
p C.new.m
module M; include Dep; end
p C.new.m

module Dep2; def n; :dep2; end; end
module M2; end
class D
  include M2
  def n; [:own, super]; end
end
begin
  D.new.n
rescue NoMethodError
  puts "no superclass method"
end
module M2; include Dep2; end
p D.new.n

module Dep3; def q(x); [:dep3, x]; end; end
module M3; end
class Root3; def q(x); [:root3, x]; end; end
class E < Root3
  include M3
  def q(x); [:own, super(x + 1)]; end
end
class F < E; end
p E.new.q(1), F.new.q(1)
module M3; include Dep3; end
p E.new.q(1), F.new.q(1)
