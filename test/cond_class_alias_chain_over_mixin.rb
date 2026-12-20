# A class opened under a condition the run decides, whose alias-method chain
# wraps a method an earlier include brought in: the alias names the module's
# method, in the same body or a later reopening in the same branch.
module Greet
  def hi = "hi"
end
if ARGV.empty?
  class A
    include Greet
    alias_method :plain_hi, :hi
    def hi = plain_hi + "!"
  end
end
p A.new.hi
if ARGV.empty?
  class B
    include Greet
  end
  class B
    alias_method :plain_hi, :hi
    def hi = plain_hi + "!"
  end
end
p B.new.hi
if ARGV.empty?
  class C
    include Greet
    alias plain_hi hi
    def hi = plain_hi + "!"
  end
end
p C.new.hi
class F
  def hi = "own"
end
if ARGV.empty?
  class F
    include Greet if ARGV.size > 5
  end
  class F
    alias_method :plain_hi, :hi
    def hi = plain_hi + "!"
  end
end
p F.new.hi
