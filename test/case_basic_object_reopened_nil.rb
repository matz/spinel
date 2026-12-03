# With `class BasicObject` reopened, nil is still a BasicObject: a subject
# that may hold nil matches `in BasicObject` and `when BasicObject` either
# way, while a nested class sharing the leaf is another class.
class BasicObject
  def blank? = true
end
module Outer
  class BasicObject; end
end

def pick(n) = n > 0 ? BasicObject.new : nil

[0, 1].each do |n|
  x = pick(n)
  puts(case x; in BasicObject then "in basic"; else "in other"; end)
  puts(case x; when BasicObject then "when basic"; else "when other"; end)
  puts(case x; in Outer::BasicObject then "in outer"; else "in not outer"; end)
end
