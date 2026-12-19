R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class Stranger
end
p R.instance_exec { instance_exec { self.instance_exec { R.saved(3).x } } }
begin
  Stranger.instance_exec { instance_exec { R.saved(4).x } }
rescue NoMethodError => e
  p e.name
end
