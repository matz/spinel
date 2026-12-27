# An exception class raised through a value (`raise k`) has objects: its
# ivars keep the order they were first assigned in, a subclass's too
class E < StandardError
  def initialize(r = true) = (r ? (@b = 1; @a = 2) : (@a = 3; @b = 4))
end
class F < E
end
[E, F].each do |k|
  begin
    raise k
  rescue => e
    p e.class, e.instance_variables
  end
end
begin
  raise F.new(false)
rescue => e
  p e.instance_variables
end
