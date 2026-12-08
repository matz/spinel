# spinel: reject-subclass: include of the builtin module Kernel under a condition only the run time decides is not supported
# Kernel is not in the ancestry of a class under BasicObject, so an include
# of it under a condition the run decides changes the class where it runs:
# include?(Kernel) answered false and respond_to? raised NoMethodError, where
# CRuby answers true and true. Refused.
class P < BasicObject
  include ::Kernel if ::ARGV.empty?
end
p P.include?(Kernel)
p P.new.respond_to?(:puts, true)
