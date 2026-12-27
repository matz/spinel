# A block given to `new` that yields on to its method's own block, where
# the initialize that runs is one of several versions: the block reaches
# the version through one more call, and its yield is still the method's
class Gate
  def initialize(a) = yield(self)
end
class Gate
  def initialize(a) = yield(a)
end if ARGV.size < 99

def through
  Gate.new(1) { |v| yield v + 1 }
end

def kept
  result = nil
  Gate.new(5) { |v| result = yield(v) }
  result
end

def twice
  through { |v| Gate.new(v) { |w| yield v, w } }
end

through { |x| p x }
p kept { |x| x * 2 }
twice { |a, b| p [a, b] }
Gate.new(7) { |v| p v }
def leaves = Gate.new(3) { |v| return v }
p leaves
