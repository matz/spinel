# spinel: reject-define-method-name
# As class_macro_after_a_computed_send_writes_its_state, where the macro
# reads the instance variable itself, with no call of a method after the
# send: Ruby defines title_b and body_b, so the macro is not expanded with
# the value it wrote before the send.
module Macros
  def attribute(name)
    @sfx = "a"
    declare(name)
    define_method("#{name}_#{@sfx}") { name.to_s }
  end
end

NAME = ARGV.size > 9 ? :quiet : :flip

class Base
  extend Macros
  def self.flip(x) = @sfx = x
  def self.quiet(x) = x
  def self.declare(n)
    send(NAME, "b")
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
