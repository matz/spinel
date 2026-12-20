# An include, prepend or extend under a condition of its own in a class
# body that a Proc or a lambda holds runs when the Proc runs and the
# condition holds, as one in a class body at the top level does.
module Greet
  def hi = "hi"
end
module Loud
  def hi = "HI"
end
module Other; end

class U
end
class V
  def hi = "own"
end
class W
end

pu = Proc.new do
  class U
    include Greet if ARGV.empty?
  end
  class V
    prepend Loud unless ARGV.size > 0
  end
  class W
    extend Greet if ARGV.size > 99
  end
  nil
end
p U.include?(Greet)
pu.call
p U.include?(Greet), U.new.hi
p V.ancestors.take(2), V.new.hi
p W.respond_to?(:hi)

class X
end
l = lambda do
  class X
    if ARGV.size > 99
      include Greet
    else
      include Other
    end
  end
  1
end
l.call
p X.include?(Greet), X.include?(Other)
