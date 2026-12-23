# --ext-class fixture: a copy hook of the reopened Object, which takes its
# self boxed, for a copy that the host makes.
class Object
  def initialize_copy(orig)
    $copied = 1
  end
end

module ExtCopyObject
  class Bin
    def initialize = @items = [1]
    def size = @items.size
  end

  #: () -> Bin
  def self.bin = Bin.new
end
