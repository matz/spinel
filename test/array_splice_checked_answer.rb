$log = []
class Keep
  def to_ary
    $log << :keep
    nil
  end
  def inspect = 'keep'
end
class Bad
  def to_ary
    $log << :bad
    42
  end
end
x = Keep.new
y = Bad.new
a = [0, 3]
p (a[1, 0] = x).equal?(x)
p a
begin
  a[1..1] = y
rescue TypeError => e
  p e.message
end
p a
begin
  a.freeze[0, 1] = y
rescue FrozenError => e
  p e.class
end
p $log
class Bad
  def to_ary(v) = [v]
end
begin
  b = [0, 3]
  b[1, 0] = y
rescue ArgumentError => e
  p e.class
end
class Parts
  def inspect = 'parts'
  def to_ary = [1, 2] unless ARGV.empty?
end
parts = Parts.new
a = [0, 3]
a[1, 0] = parts
p a
class Parts
  def to_ary = ['a', 'b']
end
a[1..1] = parts
p a

class Kept
  def to_ary = nil
end
v = Kept.new
arr = [0, :end]
arr[0, 1], n = v, 0
p arr[0].equal?(v)

class Required
  def to_ary(v) = 42
end
def replace(nullable)
  a = [0, :end]
  a[0, 1] = nullable
  p a
rescue ArgumentError => e
  p e.message
end
replace(ARGV.empty? ? nil : Required.new)
replace(ARGV.empty? ? Required.new : nil)

class Versioned
  def to_ary = 42
end
def splice(x)
  a = [0, :end]
  a[0, 1] = x
  p a
rescue TypeError => e
  p e.message
end
obj = Versioned.new
splice(obj)
class Versioned
  def to_ary = false
end
splice(ARGV.empty? ? nil : obj)
