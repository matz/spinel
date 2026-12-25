# A rebinding that would raise is not supported where the name is bound again later: the calls before the later
# binding would take it.
class << Integer
  alias_method :orig, :sqrt
  def bad(*a) = orig(*a) + 100
  def good(x) = orig(x) + 1
end
begin
  class << Integer
    alias_method :sqrt, :bad
  end
rescue NotImplementedError
  p :nie
end
p Integer.sqrt(16)
class << Integer
  alias_method :sqrt, :good
end
p Integer.sqrt(16)
