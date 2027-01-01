# The program's own Thread.new, Thread.start and Fiber.new that hand their
# block on to the builtin: the block has a $_ of its own.
class Thread
  class << self
    alias old_new new
    def new(*a, &b) = old_new(*a, &b)
    def start(*a, &b) = new(*a, &b)
  end
end

class Fiber
  class << self
    alias old_new new
    def new(&b) = old_new(&b)
  end
end

def own_new
  $_ = "outer"
  seen = Thread.new { $_ = "inner" }.value
  [seen, $_]
end
p own_new

def own_start
  $_ = "outer"
  seen = Thread.start { [$_, proc { $_ }.call] }.value
  [seen, $_]
end
p own_start

def own_fiber
  $_ = "outer"
  seen = Fiber.new { $_ = "inner" }.resume
  [seen, $_]
end
p own_fiber

def own_threads = ["a", "b", "c"].map { |x| Thread.new { $_ = x; sleep 0.02; $_ } }.map(&:value)
p own_threads
