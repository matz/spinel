# A reader's empty ivar a helper pushes an Integer into, beside an object
# of the class Marshal.load builds, whose ivar holds a String: Marshal
# writes ivars no name of them spells.
class C
  attr_reader :items

  def initialize
    @items = []
  end
end

def fill(a) = a << 1

o = C.new
fill(o.items)
o2 = Marshal.load("\x04\bo:\x06C\x06:\v@items[\x06I\"\x06s\x06:\x06EF")
p o.items, o2.items
