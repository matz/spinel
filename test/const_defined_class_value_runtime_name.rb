# const_defined? with a run-time name on a Class value the dispatch holds
# boxed (an inject's accumulator): Object, a module reopened later, and a
# value that is no Class
class Missing < StandardError; end
module Outer
  module Inner
    X = 1
  end
end
def walk(root, path)
  path.split("::").inject(root) { |m, s| m.const_defined?(s) ? m.const_get(s) : 0 }
end
p walk(Object, "Missing")
p walk(Object, "Outer::Inner::X")
p walk(Outer, "Inner::X")
p walk(Outer, "Inner::Y")
p((walk(Object, "Nope::X") rescue [$!.class, $!.message]))
p walk(Object, "String")
p((walk(Object, "x") rescue [$!.class, $!.message]))
module Outer; module Inner; class Deep; end; end; end
p walk(Outer, "Inner::Deep")
