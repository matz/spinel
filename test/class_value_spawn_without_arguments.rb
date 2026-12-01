require "json"

class Rel
  def spawn
    Rel.new
  end
end

def scoped(rel = Rel.new)
  rel = rel.spawn
  rel
end

h = JSON.parse('{"a":1}')
begin
  p scoped(h["a"]).class
rescue NoMethodError => e
  p e.class
end
p scoped.class
