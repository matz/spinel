# An include or prepend under a condition only the run decides, in a class
# body, is among the class's ancestors once it ran (include?, ancestors,
# is_a?, ===, <), with the modules it brings; one whose branch does not run
# is not.
module Mo
  def g = 1
end
module Empty; end
module Inner; def inner = :inner; end
module Outer; include Inner; end
module Pre; def g = [:pre, super]; end

class Inc
  include Mo if ARGV.empty?
  include Empty unless ARGV.size > 5
  include Outer if ARGV.empty?
  prepend Pre if ARGV.empty?
end
p Inc.include?(Mo), Inc.include?(Empty), Inc.include?(Inner)
p Inc.ancestors.take(6)
p Inc.included_modules.take(4)
p Inc.new.is_a?(Empty), Empty === Inc.new, Inc < Mo
p Inc.new.g, Inc.new.inner

class Skip
  include Mo if ARGV.size > 5
  if ARGV.size > 5 then include Empty end
  prepend Pre if ARGV.size > 5
end
p Skip.include?(Mo), Skip.include?(Empty), Skip.ancestors.take(3)
p Skip.new.is_a?(Mo), Mo === Skip.new

class Twice
  include Mo if ARGV.size > 5
  include Mo if ARGV.empty?
end
p Twice.ancestors.take(3), Twice.include?(Mo)

class Sub < Inc; end
p Sub.include?(Mo), Sub.ancestors.take(5)

class Plain
  include Empty if ARGV.size > 5
  include Empty
end
p Plain.ancestors.take(3)

# an UnboundMethod of a name such a mixin brings, beside a question of the
# ancestry
module Um; def um = :um; end
class UmYes
  include Um if ARGV.empty?
end
class UmNo
  include Um if ARGV.size > 5
end
p UmYes.include?(Um), UmNo.include?(Um)
p UmYes.instance_method(:um).bind_call(UmYes.new)
p((UmNo.instance_method(:um) rescue $!.class))
