# Module#included_modules
module M2; include Comparable; end
class A; end
class B < A; include M2; prepend Enumerable; end
p A.included_modules, Class.new.included_modules, Comparable.included_modules, M2.included_modules
p B.included_modules, Array.included_modules, BasicObject.included_modules
o = A.new
o.extend(M2)
p o.singleton_class.included_modules, A.singleton_class.included_modules
