# MemoryPointer#autorelease= and FFI.errno= give their argument, as the gem's
# do, when they are called with send or through a Method.
require "ffi"

# Has the same writers, so a call on either receiver finds its method at run time.
class Settings
  def autorelease=(v); @autorelease = v; end
  def errno=(v); @errno = v; end
end

def autorelease(x, v) = [x.send(:autorelease=, v), x.method(:autorelease=).call(v)]
def errno(x, v) = [x.send(:errno=, v), x.method(:errno=).call(v)]

memory = FFI::MemoryPointer.new(:int)
p memory.send(:autorelease=, true), memory.method(:autorelease=).call(true)
p FFI.send(:errno=, 2), FFI.method(:errno=).call(2)
p autorelease(Settings.new, true), autorelease(memory, true)
p errno(Settings.new, 2), errno(FFI, 2)
