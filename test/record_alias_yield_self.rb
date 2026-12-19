R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
  def instance_exec
    yield
  end
end
p R.instance_eval { R.instance_exec { R.saved(1).x } }
p R.instance_eval { instance_exec { R.saved(2).x } }
begin
  R.instance_exec { R.saved(3).x }
rescue NoMethodError => e
  p e.name
end
