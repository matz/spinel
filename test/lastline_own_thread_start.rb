# The block of the program's own Thread.start or Fiber.new runs in the
# caller's frame, and writes the caller's $_.
class Thread
  def self.start = yield
end

class Fiber
  class << self
    def new = yield
  end
end

def own_start
  $_ = "outer"
  Thread.start { $_ = "inner" }
  $_
end
p own_start

def own_fiber
  $_ = "outer"
  Fiber.new { $_ = "inner" }
  $_
end
p own_fiber

# (Thread.new and Thread.fork are the builtin's)
def builtin_new
  $_ = "outer"
  Thread.new { $_ = "inner" }.join
  Thread.fork { $_ = "forked" }.join
  $_
end
p builtin_new
