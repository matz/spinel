# spinel: reject-define-method-name
# A send of a name the run picks reaches a method a define_method of a
# literal name makes, which redefines what the macro reads: Ruby defines
# body_b, so the macro is not expanded with the old name.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

module Switch
  define_method(:go) { |x| Base.define_singleton_method(:sfx) { "b" }; x }
end

class Switcher
  include Switch
end

NAME = ARGV.size > 9 ? :quiet : :go
SWITCH = Switcher.new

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
