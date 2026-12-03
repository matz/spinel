# spinel: not-cruby -- a compile-time refusal
# A write through the class object's writer is checked against the
# class-method reader's declaration under --strict-rbs.
class C
  #: () -> Array[String]
  def self.items = @items
  class << self; attr_writer :items; end
end
C.items = [2]
p C.items
