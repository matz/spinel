# A program that requires json keeps the facts that rest on the compiler
# seeing all the code it runs: JSON::Coder#load_file calls the Coder's own
# load, not Kernel#load. So a class-body macro whose residual reads the
# constant Lib::HasMany expands.
require "json"
require "tmpdir"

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
p Todo.new.comments
p Todo.has_manys.map(&:name)

path = File.join(Dir.tmpdir, "class_body_macro_residual_constant_with_json_#{Process.pid}.json")
File.write(path, '{"a":[1,2]}')
p JSON::Coder.new.load_file(path)
File.delete(path)
