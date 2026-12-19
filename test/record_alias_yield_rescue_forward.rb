R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class Runner
  def self.wrap(&b)
    begin
      yield
    rescue NoMethodError => e
      p e.name
    end
    R.instance_exec(&b)
  end
end
p Runner.wrap { R.saved(1).x }
