require_relative 'cxl_sample'

RESUME = Queue.new
DONE = Queue.new
class SlowNumber
  def to_int
    RESUME << true
    raise "callback stalled" unless DONE.pop(timeout: 10)
    41
  end
end

# The callback needs the extension lock to return while another C call waits.
def beside_callback
  ready = Queue.new
  inside = Thread.new do
    n = CxlSample.callback do |value|
      ready << true
      RESUME.pop
      value + 1
    end
    DONE << true
    n
  end
  ready.pop
  p yield, inside.value
end

beside_callback { CxlSample.number(SlowNumber.new) }
table = Hash.new do |h, k|
  RESUME << true
  raise "callback stalled" unless DONE.pop(timeout: 10)
  k + 9
end
beside_callback { CxlSample.lookup(table) }
begin
  CxlSample.number(Object.new)
rescue TypeError => error
  p error.class
end
p CxlSample.serialized
