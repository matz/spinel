class Hooked
  def self.method_missing(n, *a) = [:mm, n, a]
end
class Sub < Hooked; end
KS = [Sub, Hooked]
KS.each do |k|
  p k.zork(1)
end
