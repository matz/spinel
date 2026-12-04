# A require_relative in a method body loads its file when the method
# runs, and the file's top level may define anything: here it redefines
# what the macro reads. A class-body macro after a call that may reach it
# waits for it, refused (it was expanded with the old Base.sfx).
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (require_relative("class_macro_after_a_file_load_in_a_method_lib/flip") if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
