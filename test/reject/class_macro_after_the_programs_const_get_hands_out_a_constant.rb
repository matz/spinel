# spinel: reject-define-method-name
# A const_get the program defines answers LIST's Array for another name, to
# code that changes it, in a method a send of a computed name runs. Ruby
# defines title_1 and body_2: the second macro call is not expanded with the
# Array as the source spells it.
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
  def self.const_get(n) = super(:LIST)
  def self.grab = Base.send(:const_get, :OPS) << 2
  def self.declare(n)
    send(OPS[ARGV.size])
    nil
  end
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
