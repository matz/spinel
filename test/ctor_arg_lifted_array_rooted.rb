# A new Integer Array passed to a constructor whose parameter takes the
# general Array is converted at the call, and the converted Array is held
# while the constructor allocates the object.
class Img
  def initialize(bytes) = @bytes = bytes
  attr_reader :bytes
  def put(off, n, data) = @bytes[off, n] = data
end
Img.new(+"text")
Img.new(Array.new(4, "-")).put(1, 2, ["a", "b"])
imgs = (0...300_000).map { |i| Img.new(Array.new(3, i)) }
bad = (0...300_000).select { |i| imgs[i].bytes != [i, i, i] }
p bad.size
p imgs[299_999].bytes
