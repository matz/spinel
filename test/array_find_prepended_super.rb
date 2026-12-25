# A detect prepended to Array that hands a splat to super reaches Array's, with no block.
module Tagged
  def detect(*a) = [:tagged, super(*a[0, 1]).class]
end
class Array
  prepend Tagged
end
p [1].detect(1, 2)
p [1].detect
