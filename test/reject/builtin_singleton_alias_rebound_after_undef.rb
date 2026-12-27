class << Integer
  alias_method :orig, :sqrt
  def bad(*a) = orig(*a) + 100
end
class << Integer
  undef sqrt
end
begin
  class << Integer
    alias_method :sqrt, :bad
  end
rescue NotImplementedError
  p :nie
end
begin
  p Integer.sqrt(16)
rescue NoMethodError => e
  p e.name
end
