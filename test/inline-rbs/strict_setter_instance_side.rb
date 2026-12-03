# spinel: not-cruby -- a compile-time refusal
# A class-method reader declares the class object's @items, and an instance's
# writer of the name has no declaration: --strict-rbs does not check the
# instance's write against the class object's declaration. The write is
# refused for the slot, which the class lays out from that one type.
class C
  #: () -> Array[String]
  def self.items = @items
  attr_accessor :items
  @items = ["a"]
end
c = C.new
c.items = [2]
p c.items
