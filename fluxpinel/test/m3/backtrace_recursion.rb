# Repeated frames have the same text and can be edited independently.
def left(n)
  raise "done" if n == 0
  right(n - 1)
end

def right(n)
  left(n - 1)
end

begin
  left(12)
rescue RuntimeError => e
  lines = e.backtrace
  p lines.map { |line| line.split(":").last(2) }
  p lines[1] == lines[3], lines[1].equal?(lines[3])
  lines[1] << "changed"
  p lines[3] == lines[5], lines[1] == lines[3]
end
