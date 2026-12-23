# spinel: reject-define-method-name
# A const_get sent by its name, of a constant the source spells, hands out the
# Array to code that changes it, in a method a send of a computed name runs.
# Ruby defines title_1 and body_2: the second macro call is not expanded with
# the Array as the source spells it.
LIST = [1]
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
  def self.grab = Object.send(:const_get, :LIST) << 2
  def self.declare(n)
    send(OPS[ARGV.size])
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
