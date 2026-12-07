# spinel: reject-define-method-name
# The program writes another constant named Lib after the macro call:
# Foo::Lib, a module nested in Foo. Only a plain top-level header is taken
# for a reopening of the first Lib, so the residual's `Lib::HasMany` is not
# written into Todo's body, and the macro's define_method is refused.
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

class Todo
  extend Lib::Macros
  has_many :comments
end

module Foo
  module Lib
    HasMany = 1
  end
end

p Todo.new.comments
p Todo.has_manys
