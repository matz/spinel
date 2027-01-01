# An ordinary call evaluates its arguments before checking a nil receiver.
# A non-nil receiver keeps the value read before an argument changes it.
def bounds(log)
  log << :bounds
  1..3
end

def check_number(k)
  x = k == 0 ? nil : 7
  y = k == 0 ? nil : 2.5
  log = []
  begin
    p x.clamp(bounds(log))
  rescue => e
    p e.class
  end
  begin
    x.anybits?((log << :mask; 1))
  rescue => e
    p e.class
  end
  begin
    p y.clamp((log << :float; 1..3))
  rescue => e
    p e.class
  end
  begin
    x.clamp((log << :raise; raise "argument"; 1..3))
  rescue => e
    p e.class
  end
  p x&.clamp((log << :safe; 1..3))
  begin
    p x.clamp((log << :write; x = 2; 1..3))
  rescue => e
    p e.class
  end
  p x
  p log
end

check_number(ARGV.size)
check_number(ARGV.size + 1)
