# spinel: reject-unsupported: given a Proc (`&b`) in a program with a def in a block
# A def in a block that a method hands to module_eval as its &b is the
# module's instance method in CRuby. Spinel defined it on main where the block
# is written, and the module had none; such a call is refused.
module Foo
end
def foo(&b)
  Foo.module_eval(&b)
end
foo {
  def bar
    :bar
  end
}
p Foo.instance_methods(false)
