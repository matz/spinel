class A; def a = 1; end
p A.instance_methods(false)
class A; def late = 1; end
module M; def mm = 1; end
p M.instance_methods.sort
module M; def mm2 = 2; end
p M.instance_methods.sort
