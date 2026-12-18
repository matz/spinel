# A class's def that calls super beside a guarded include of a module the
# class, or its superclass, already includes: the module's method is in the
# ancestors once, so it runs once.

class Root; def m; :root; end; end
module Dep; def m; [:dep, super]; end; end
module M; end
x = 1
module M; include Dep; end

class C < Root
  include Dep
  include M
  def m; [:own, super]; end
end

class Sup < Root; include Dep; end
class D < Sup
  include M
  def m; [:own, super]; end
end

p C.new.m
p D.new.m
p x
