# spinel: reject-define-method-name
# A send of a name the run picks on a Proc may be its call, which redefines
# what the macro reads: Ruby defines body_b, so the macro is not expanded
# with the old name.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

NAME = ARGV.size > 9 ? :quiet : :call
SWITCH = proc { |x| Base.define_singleton_method(:sfx) { "b" }; x }

class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n)
    SWITCH.send(NAME, 1) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
