# A constant written in a nested program module named Errno is that
# constant.
module Reports
  module Errno
    X = 1
    LIST = [1, 2]
  end
end
p Reports::Errno::X
p Reports::Errno::LIST
p Errno::ENOENT
