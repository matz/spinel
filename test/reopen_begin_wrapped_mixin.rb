# An include or prepend a reopening runs inside a begin takes effect
# where it runs: a call made before the reopening does not reach the
# module's method.
module A
  def render(x) = "A #{x}"
end
module B
  def render(x) = "B(#{super})"
end
module C
  def render(x) = "C(#{super})"
end
module D
  def render(x) = "D(#{super})"
end
class Staged
  include A
  include B
end
puts Staged.new.render(4)
class Staged
  begin; include C; ensure; nil; end
  include D
end
puts Staged.new.render(5)

module L
  def speak = "L " + super
end
class Dd
  def speak = "d"
end
class Ee < Dd; def speak = "e " + super(); end
p Ee.new.speak
class Dd
  begin prepend L end
end
p Ee.new.speak

module Ra; def r = "A"; end
module Rc; def r = "C(#{super})"; end
class Sx; include Ra; end
p Sx.new.r
class Sx
  begin
    begin; include Rc; end
  end
end
p Sx.new.r
