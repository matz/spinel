# A bare super from a (...) method into instance_variable_get, called with a name and then with none.
class K
  def initialize = @a = 5
  def instance_variable_get(...)
    super
  end
end
k = K.new
p k.instance_variable_get(:@a)
begin
  k.instance_variable_get
rescue ArgumentError, NameError => e
  # (NameError where CRuby raises ArgumentError; a failed method lookup is not that)
  puts e.class == NoMethodError ? "no method" : "raised"
end
