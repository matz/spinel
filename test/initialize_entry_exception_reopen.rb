# A construction of reopened Exception through a call site used both before
# and after the reopenings runs builtin Exception#initialize until the first
# def runs, then each version in turn.
$seen = []

def make
  Exception.new("msg")
end

p [make.message, $seen.dup]

class Exception
  def initialize(m)
    $seen << :first
  end
end

make
p $seen.dup

class Exception
  def initialize(m)
    $seen << :second
  end
end

make
p $seen
