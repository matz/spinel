class Pt
  def initialize(x) = @x = x
  def show = "pt#{@x}"
end

begin
  throw :gone, Pt.new(1)
rescue UncaughtThrowError => e
  p e.tag, e.value.show
end

def deep(n)
  return throw(:far, Pt.new(n)) if n == 0
  deep(n - 1)
end
begin
  deep(3)
rescue UncaughtThrowError => e
  p e.value.show
end

t = Thread.new { Pt.new(2) }
p t.value.show
begin
  throw :plain, 42
rescue UncaughtThrowError => e
  p e.value + 1
end
