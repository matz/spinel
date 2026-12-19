R = Struct.new(:x)
class << R
  alias saved []
  protected :saved
  def instance_eval
    yield
  end
end
begin
  p R.instance_eval { R.saved(1).x }
rescue NoMethodError => e
  p e.name
end
pr = proc { R.saved(2).x }
begin
  p R.instance_eval(&pr)
rescue NoMethodError => e
  p e.name
end
