# spinel: reject-define-method-name
# A send of a computed name may be const_get, which hands out a constant's
# Array to code that changes it. The source only reads LIST by its name,
# yet Ruby defines title_1 and body_2: the second macro call is not
# expanded with the Array as the source spells it.
NAME = ARGV.size > 9 ? :quiet : :const_get
LIST = [1]

module Macros
  def attribute(name)
    define_method("#{name}_#{LIST.size}") { name.to_s }
    declare(name)
  end
end

class Base
  extend Macros
  def self.quiet(x) = [x]
  def self.declare(n)
    send(NAME, :LIST) << 2
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
