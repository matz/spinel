# The lookup fails before bind_call evaluates the object or arguments.
class Found
  def render(x) = x
end
class Missing
end
module Empty
end

def argument
  puts "evaluated"
end

[Missing, Empty, 7].each do |k|
  k.instance_method(:render).bind_call(argument, argument)
rescue NoMethodError => e
  p e.name, e.receiver, e.args
rescue NameError => e
  p e.name, e.receiver, e.message
end

k = ARGV.empty? ? Missing : Found
begin
  k.instance_method("render").bind_call(argument, argument)
rescue NameError => e
  p e.name, e.receiver
end

# A String becomes a Symbol once an accessor interns it.
def lookup(k)
  k.instance_method("unseen_render_xyz").bind_call(argument)
rescue NameError => e
  p e.name, e.receiver
end
lookup(k)
class Found
  private attr_reader "unseen_render_xyz"
end
lookup(k)

begin
  k.instance_method("odd\"name").bind_call(argument)
rescue NameError => e
  p e.name, e.message
end
