class Base
  def method_missing(n, *a, &b)
    return "mm:#{n}" if n.to_s.start_with?("x")
    super
  end
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("x") || super
end
class K < Base
  def ya = super
end
begin
  K.new.ya
rescue NoMethodError => e
  puts e.message
  puts e.name.inspect
end
