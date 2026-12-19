R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class R
  def self.instance_exec
    yield
  end
  def self.read
    R.instance_exec { R.saved(1).x }
  end
end
p R.read
