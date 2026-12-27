# A builtin reopened for a new name only, and a module main includes that
# takes nil's `==`, which reads a constant assigned after its call.
class Integer
  def cebi_double = self * 2
end

module CebiEqual
  def ==(other) = (puts(defined?(CEBI_LATE) ? CEBI_LATE : -1); false)
end
include CebiEqual

CEBI_SAME = nil == 1
CEBI_LATE = 5
p CEBI_SAME, 4.cebi_double
