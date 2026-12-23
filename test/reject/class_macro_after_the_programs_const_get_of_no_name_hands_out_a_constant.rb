# spinel: reject-define-method-name
# A const_get the program defines takes no name and changes LIST's Array, and
# a send of a computed name that passes nothing runs it. Ruby defines title_1
# and body_2: the second macro call is not expanded with the Array as the
# source spells it.
LIST = [1]
OPS = [:const_get, :quiet]
module Macros
  def attribute(name)
    define_method("#{name}_#{LIST.size}") { name.to_s }
    declare(name)
  end
end
class Base
  extend Macros
  def self.quiet = nil
  def self.const_get = super(:LIST) << 2
  def self.declare(n)
    send(OPS[ARGV.size])
    nil
  end
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
