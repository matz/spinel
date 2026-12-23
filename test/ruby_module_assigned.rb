# Assigned from inside a module, with a String name and by multiple assignment.
module Foo
  Object.const_set("Ruby", 3)
end
p Ruby
module Foo
  ::Ruby, B = 4, 5
end
p Ruby, Foo::B
