R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
end
class Child < R
  p R.saved(1).x
end
class Unrelated
  begin
    p R.saved(2)
  rescue NoMethodError
    p :denied
  end
end
