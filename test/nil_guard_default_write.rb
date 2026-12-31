# The callback installed by a default can change x after the guard reads it.

def guarded(x, install = ($cb = -> { x = nil; true }))
  return :none unless x && $cb.call
  x.nil? ? :clobbered : :still_symbol
end

p guarded(:hello)
p guarded(nil)
