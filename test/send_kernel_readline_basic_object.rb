# A send of Kernel's gets or readline to an object of a program class reads ARGF's next line, as the bare call
# does, in a program that names BasicObject too: the send's receiver has Kernel, whatever a BasicObject's self
# could be elsewhere.
class R; end
class B < BasicObject
  def hi = 1
end
r = R.new
p r.send(:readline)
p r.__send__(:gets)
p B.new.hi
p r.send(:gets)
begin
  r.send(:readline)
rescue EOFError => e
  p e.class
end
