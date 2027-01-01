# Fiddle::Pointer#free= gives nil, as CRuby's does, when called with send or
# through a Method, not the free function argument.
# spinel: share
require "fiddle"

# Has the same writer, so a call on either class finds its method at run time.
class Settings
  def free=(v); @free = v; end
end

def set_free(x, v) = [x.send(:free=, v), x.method(:free=).call(v)]

pointer = Fiddle::Pointer.malloc(8, Fiddle::RUBY_FREE)
p pointer.send(:free=, Fiddle::RUBY_FREE), pointer.method(:free=).call(nil)
p pointer.send(:free=, Fiddle::RUBY_FREE)
p set_free(Settings.new, 1)
p set_free(pointer, Fiddle::RUBY_FREE)
p set_free(pointer, nil)
p pointer.send(:free=, Fiddle::RUBY_FREE)

# Direct assignment still gives the right-hand side.
p (pointer.free = Fiddle::RUBY_FREE).equal?(Fiddle::RUBY_FREE)
