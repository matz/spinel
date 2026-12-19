class Other; end
Row = Struct.new(:x)
class << Row
  alias saved []
  protected :saved
  def run
    Other.instance_eval { Row.saved(1) }
  end
end
begin
  p Row.run
rescue NoMethodError
  p :denied
end
