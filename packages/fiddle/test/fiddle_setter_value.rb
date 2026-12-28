# Fiddle::Pointer#size= gives its argument, as CRuby's does, when it is called
# with send or through a Method, not the Integer it stored.
require "fiddle"

# Has the same writer, so a call on either class finds its method at run time.
class Settings
  def size=(v); @size = v; end
end

def size(x, v) = [x.send(:size=, v), x.method(:size=).call(v)]

pointer = Fiddle::Pointer.malloc(8, Fiddle::RUBY_FREE)
p pointer.send(:size=, 4.5), pointer.method(:size=).call(4.5)
p size(Settings.new, 4.5), size(pointer, 4.5), pointer.size
