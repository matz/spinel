# A block parameter the def writes before passing it on is no longer the
# caller's block: here `run` passes on a stored Proc that defines, so the
# macro after `declare` waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
PR = proc do
  Base.define_singleton_method(:sfx) { "b" }
  1
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.go = yield
  def self.run(&b)
    b = PR
    go(&b)
  end
  def self.declare(n) = run { 1 }
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
