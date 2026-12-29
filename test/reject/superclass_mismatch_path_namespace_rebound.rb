# A path superclass `M::Base` read twice, with `M` given another module
# between the two headers: the two reads name different classes, and the
# second header is a superclass mismatch.
module A; class Base; end; end
module B; class Base; end; end
M = A
class C < M::Base; end
M = B
class C < M::Base; def x = 1; end
p C.new.respond_to?(:x)
