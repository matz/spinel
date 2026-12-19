R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class Runner
  def self.wrap(&b)
    yield
    R.instance_exec(&b)
  end
end
begin
  p Runner.wrap { R.saved(1).x }
rescue NoMethodError => e
  p e.name
end
