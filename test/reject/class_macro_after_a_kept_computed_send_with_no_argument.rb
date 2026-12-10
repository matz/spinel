# A kept value of a computed send with no argument may be a Symbol's
# to_proc, which runs boom when called (CRuby: [:body_b, :title_a]);
# refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Box
  def boom(*) = (Base.define_singleton_method(:sfx) { "b" }; 1)
end
PR = :boom.send(ARGV.size > 9 ? :x : :to_proc)
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (PR.call(Box.new) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
