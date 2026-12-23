# spinel: reject-define-method-name
# A const_get of a computed name hands out a constant's String to a method
# only a String has, which changes it: Ruby defines title_2 and body_1, so the
# second macro call is not expanded with the String as the source makes it.
WHICH = ["TEXT", "OTHER"]
TEXT = %w[a b].join

module Macros
  def attribute(name)
    define_method("#{name}_#{TEXT.size}") { name.to_s }
    declare(name)
  end
end

class Base
  extend Macros
  def self.declare(n)
    Object.const_get(WHICH[ARGV.size]).chop!
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
