# A constant written in a program module named Errno is that constant.
module Errno
  X = 1
  NAME = "s"
end
p Errno::X
p Errno::NAME

def bump
  Errno::X + 1
end
p bump

p Errno::ENOENT
p Errno::ENOENT.new.message
