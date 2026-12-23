class Base
  def respond_to_missing?(n, ip = false) = n.to_s.start_with?("dyn_") || super
  def method_missing(n, *a) = n.to_s.start_with?("dyn_") ? n : super
end
p Base.new.respond_to?(:dyn_x)
