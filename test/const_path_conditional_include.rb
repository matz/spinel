# A constant a program module brings through an include that may not run
# (under a condition the run decides) is found through the including
# class or module where the include ran, and is CRuby's NameError where
# it did not.
module Base
  LIMIT = 7
  NAME = "base"
end
module Own
  include Base if ARGV.empty?
end
p Own.const_get(:LIMIT, true)
p Own::LIMIT
p Own.const_get(:LIMIT)
p Own.const_defined?(:LIMIT)
p Own::NAME
p((Own.const_get(:LIMIT, false) rescue $!.class))

class Holder
  include Base if ARGV.empty?
  def lim = LIMIT
end
p Holder.new.lim
p Holder::LIMIT

module Other
  (!ARGV.any? ? (include Base) : nil)
end
p Other::LIMIT
p Other.const_get(:LIMIT, true)

module Never
  include Base if ARGV.size > 5
end
p((Never::LIMIT rescue $!.message))
p((Never.const_get(:LIMIT) rescue $!.message))
p Never.const_defined?(:LIMIT)

