# `o.require(:x)` runs Kernel's where o is Kernel itself, and a Symbol is a
# path where a method_missing answers its to_path: the file it loads may
# redefine what the macro reads, so the macro after it waits, refused. The
# method_missing is an alias's here, and Array#prepend hands Kernel over.
class Symbol
  def path_for(name, *args) = name == :to_path ? File.expand_path("none.rb", __dir__) : super
  alias method_missing path_for
end
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Params
  def require(key) = key
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(name) = [Params.new].prepend(Kernel).each { |o| o.require(:x) }
  attribute :title
  attribute :body
end
