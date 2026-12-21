# spinel: reject-define-method-name
# A send of a computed name handed a name the program defines may be
# module_function, which in Ruby makes Base.sfx answer the instance
# method's "b". Ruby defines title_a and body_b, so the second macro call
# is not expanded with the singleton method sfx had before the send.
NAME = ARGV.size > 9 ? :quiet : :module_function

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

module Base
  extend Macros
  def self.quiet(x) = x
  def self.sfx = "a"
  def sfx = "b"
  def self.declare(n)
    send(NAME, :sfx) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
