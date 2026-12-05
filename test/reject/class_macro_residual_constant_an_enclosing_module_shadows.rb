# A class-body macro's residual reads `Lib::HasMany`, its def in module
# Lib::Macros. The class stands in module Outer, which has a `Lib` of its
# own (Outer::Lib) that the class body would read; the def's scopes read
# the top-level Lib (CRuby: [#<struct Lib::HasMany name="c">]). The
# residual can't be written into the class body; refused.
module Lib
  HasMany = Struct.new(:name)
  module Macros
    def has_manys = (@has_manys ||= [])
    def has_many(name)
      has_manys << Lib::HasMany.new(name.to_s)
      define_method(name) { name.to_s }
    end
  end
end
module Outer
  module Lib
    HasMany = Struct.new(:outer)
  end
  class Todo
    extend ::Lib::Macros
    has_many :c
  end
end
p Outer::Todo.has_manys
