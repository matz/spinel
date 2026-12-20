# An `inherited` hook defined by name from outside the class body
# (`def Inner.inherited(k)`) fires for a later subclass when the class was
# defined under an `if` the run decides, at the top level and in a module.
module Outer
  class Inner; end if ARGV.empty?
end
module Outer
  def Inner.inherited(k)
    puts "Inner got #{k}"
    super
  end
end
class InnerKid < Outer::Inner; end
class Top; end if ARGV.empty?
class Early < Top; end
def Top.inherited(k) = puts("Top got #{k}")
class Late < Top; end
class Two; end if ARGV.empty?
class Two; end if ARGV.size > 5
def Two.inherited(k) = puts("Two got #{k}")
def Two.tag = :t
class TwoKid < Two; end
p TwoKid.tag
