# A yield in the block a constructor runs splices the block one level out;
# a break there leaves the call that received that block, not `new`.

class Box
  attr_reader :v
  def initialize(v)
    @v = v
    yield
  end
end

class Outer
  def initialize
    Box.new(1) { yield }
  end
end

def make(f)
  begin
    Box.new(f) { yield; break :ib if f }
  rescue => e
    p [:make_rescue, e.message]
  end
  :make_end
end

def make_in_rescue
  begin
    raise "x"
  rescue
    Box.new(2) { yield }
  end
  :make_in_rescue_end
end

def make_ensure
  Box.new(3) { yield }
ensure
  p :make_ensure
end

def make_nested
  Outer.new { yield }
  :make_nested_end
end

def make_fwd(&b)
  Box.new(4, &b)
  :make_fwd_end
end

def wrap_fwd
  make_fwd { yield }
end

p(make(false) { break :done })
p(make(true) { 1 })
p(make_in_rescue { break :r })
p $!
p(make_ensure { break :e })
p(make_nested { break :n })
p(wrap_fwd { break :f })
p [make(false) { break 1 }, make_in_rescue { break 2 }]
p(make_in_rescue { 7 })
x = make(false) { break }
p x
begin
  raise "later"
rescue => e
  p [:top, e.message]
end
p $!
