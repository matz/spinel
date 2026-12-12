# A `def autoload` of the program that does not call super is a method like
# any other: a call that reaches it loads nothing, and an autoload on a
# module it does not reach registers as ever.
class AoRegistry
  def self.autoload(name, path) = puts("own #{name}")
  autoload :Skipped, File.join(__dir__, "autoload_own_method", "missing")
end
AoRegistry.autoload(:Again, File.join(__dir__, "autoload_own_method", "missing"))
p AoRegistry.const_defined?(:Skipped)

module AoPlain
  autoload :Real, File.join(__dir__, "autoload_own_method", "lib")
end
p AoPlain::Real
