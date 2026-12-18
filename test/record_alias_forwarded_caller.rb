R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class R
  def self.wrap(&b)
    instance_exec(&b)
  end
end
p R.wrap { R.saved(1).x }
