# A Regexp boxed beside another kind answers frozen? true, before and after
# its freeze, as a literal's typed frozen? does, and a Method bound to one
# keeps it through a collection.
r = [/a+/, 1].first
p r.frozen?
p r.freeze.frozen?
p r.freeze.source
src = Regexp.instance_method(:source)
ms = [/x|y/, /b+/].map { |re| src.bind(re) }
GC.start
p ms.map(&:call)
