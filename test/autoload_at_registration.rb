# An autoload loads its file as a require of the path does, by the time the
# constant is used, and answers nil; its receiver and its name are evaluated as written.
# The constant is then one like any other: the constant table answers for
# it, a class header opens a scope the file defined, and a mixin reads a
# module that is there.
module ArHolder
  x = autoload(:A, File.join(__dir__, "autoload_at_registration", "a"))
  p x
end
def ar_name(n) = (puts "name #{n}"; n)
p ArHolder.autoload(ar_name(:B), File.join(__dir__, "autoload_at_registration", "b"))
p ArHolder::A, ArHolder::B
p ArHolder.const_defined?(:A), ArHolder.constants.sort
p ArHolder.const_get(:B)

autoload :ArNs, File.join(__dir__, "autoload_at_registration", "ns")
class ArNs::Child < ArNs::Base
  def v = 7
end
p ArNs::Child.new.v, ArNs::Child.new.base
p Object.const_defined?(:ArNs)

autoload :ArMix, File.join(__dir__, "autoload_at_registration", "mix")
class ArUser
  include ArMix if ARGV.empty?
end
p ArUser.new.ar_hi
include ArMix
p ar_hi
