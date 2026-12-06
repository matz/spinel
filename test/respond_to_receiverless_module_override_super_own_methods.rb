# The same through a module Object prepends, whose method records the question
# before it asks super.
$asked = []
module Zz
  def respond_to?(s, inc = false)
    $asked << [s, inc] unless s == :to_ary
    s == :zz || super
  end
end
class Object; prepend Zz; end

class P
  def hi = 1
  private def sec = 2
  def a = [respond_to?(:sec), respond_to?(:sec, true), respond_to?(:hi), respond_to?(:zz), respond_to?(:nope)]
end
p P.new.a
p $asked
