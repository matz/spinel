module Math
  def cbrt(x) = [:own, x]
end
class CbrtUser; include Math; end
p CbrtUser.new.cbrt(8)
p CbrtUser.new.send(:cbrt, 27)
p CbrtUser.new.respond_to?(:cbrt)
