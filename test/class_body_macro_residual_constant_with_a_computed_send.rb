# A class-body macro's residual reads a constant (`Lib::HasMany`) in a
# program that also sends a computed name (`send(name)` on another class).
# A send of one argument reaches no const_set or autoload, and where it
# reaches remove_const or an eval of a String it raises NotImplementedError
# (class_body_macro_residual_constant_computed_send_guard), so the send
# leaves the constant bound once and the residual is written into the class
# body as is.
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
