R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class Runner
  def self.wrap(&b)
    yield
    Runner.instance_exec(&b)
  end
end
class R
  def self.read
    Runner.wrap { p R.saved(3).x }
  rescue NoMethodError => e
    p e.name
  end
end
R.read
