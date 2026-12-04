# The same with a def on the class, written in the method's branch: the
# def is the singleton method's, `def Base.sfx` (CRuby:
# [:body_b, :title_b]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n)
    if n == :body
      def Base.sfx = "b"
    end
  end
  attribute :body
  attribute :title
end

p Base.instance_methods(false).sort
