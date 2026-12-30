require_relative 'cxl_sample'
class Thread
  def self.current = nil
end
t = CxlSample.current
p CxlSample.read(t)
p CxlSample.write(t, "kept".dup)
GC.start
p CxlSample.read(CxlSample.current)
p CxlSample.write(t, nil)
p CxlSample.read(t)
