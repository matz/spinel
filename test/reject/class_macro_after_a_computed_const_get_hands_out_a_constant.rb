# spinel: reject-define-method-name
# A const_get of a computed name hands out a constant's Array to code that
# changes it, in a method a send of a computed name runs. The source only
# reads LIST by its name, yet Ruby defines title_1 and body_2: the second
# macro call is not expanded with the Array as the source spells it.
LIST = [1]
WHICH = ["LIST", "OTHER"]
OPS = [:grab, :quiet]

module Macros
  def attribute(name)
    define_method("#{name}_#{LIST.size}") { name.to_s }
    declare(name)
  end
end

class Base
  extend Macros
  def self.quiet = nil
  def self.grab = Object.const_get(WHICH[ARGV.size]) << 2
  def self.declare(n)
    send(OPS[ARGV.size])
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
