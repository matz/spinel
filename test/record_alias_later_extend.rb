module Words
  def private_class_method(*n)
    p :called
  end
end
R = Struct.new(:x)
class << R
  alias saved []
end
class R
  private_class_method :saved
  extend Words
end
begin
  p R.saved(1).x
rescue NoMethodError => e
  p e.name
end
