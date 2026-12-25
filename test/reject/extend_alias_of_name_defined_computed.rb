# The class may define `copied` under a computed name, ahead of the module's
# alias: the alias is not bound over it.
module Copies
  def orig = "module"
  alias copied orig
end

class Holder
  extend Copies

  def self.orig = "own"

  define_singleton_method("cop" + "ied") { "computed" }
end

p Holder.copied
