# A <=> the program gives Kernel answers for true, false and nil, boxed where it
# may answer nil or a String.
module Kernel
  def <=>(o); o ? "x" : nil; end
end
p(false <=> false)
p(true <=> true)
p(nil <=> nil)
p(nil <=> 3)
t = 1 > 0
r = (t <=> t)
p r
t <=> t
if (t <=> false)
  p 1
else
  p 2
end
p [true, false, nil].map { |v| v <=> v }
