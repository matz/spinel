R = Struct.new(:x)
def tick
  puts :once
  7
end
def nested
  R.saved(R.saved(R.saved(tick).x).x).x
end

k = R
begin
  p k.saved(1)
rescue NoMethodError => e
  p [e.name, e.args, e.receiver]
end
class << R
  alias_method :saved, :[]
end
p k.saved(2)

p nested
