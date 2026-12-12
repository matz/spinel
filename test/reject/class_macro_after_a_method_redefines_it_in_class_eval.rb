# A method run before a class-body macro redefines the macro through a def
# in a class_eval block of its body. The load record holds that def as the
# version the body makes, but such a version enters the record only once
# the walk is done: at the macro's point the record answers the old def,
# which CRuby no longer runs (it prints "r title"). Refused.
module Macros
  def column(name) = define_method(name) { "col #{name}" }
end
def redo_column = Macros.class_eval { def column(n) = define_method(n) { "r #{n}" } }
redo_column
class Base
  extend Macros
  column :title
end
p Base.new.title
