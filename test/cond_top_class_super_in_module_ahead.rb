# A superclass constant names the class its lookup finds where the header
# stands: a top-level class defined under a condition that ran, not the
# module's own class of the name that a later body defines.
if ARGV.empty?
  class B; end
end
module Outer
  class H < B; end
end
module Outer
  class B; end
end
p Outer::H.superclass
p Outer::B.superclass

x = if !ARGV.any? then class C; def hi = :top; end else [] end
module Outer
  class K < C; end
  class C; def hi = :outer; end
end
p Outer::K.superclass, Outer::K.new.hi
