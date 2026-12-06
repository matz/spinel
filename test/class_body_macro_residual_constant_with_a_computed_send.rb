# A class-body macro's residual reads a constant (`Lib::HasMany`) in a
# program that also sends a computed name (`send(name)` on another class).
# Spinel's dispatch of a computed name reaches no remove_const, const_set
# or autoload, so the send leaves the constant bound once and the residual
# is written into the class body as is.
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
class Ctl
  def hello = :hi
end
class Todo
  extend Lib::Macros
  has_many :comments
end
p Todo.new.comments
p Todo.has_manys
p Ctl.new.send([:hello, :zz][ARGV.size])
