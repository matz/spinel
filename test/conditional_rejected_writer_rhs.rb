class ReadOnly
  def x = 1
end

def maybe(flag)
  p :rhs
  flag ? 2 : nil
end

o = ReadOnly.new
begin
  o.x &&= maybe(false)
rescue NoMethodError
  p :missing
end

def failed
  raise "rhs"
end

begin
  o.x &&= failed
rescue RuntimeError => e
  p e.message
end
