# A spawn that raises after it copied a standard descriptor for one slot
# releases the copy: the count of open descriptors is the same after the
# rescued failures.
def open_fds = Dir.children("/dev/fd").size

r, w = IO.pipe
r.close

before = open_fds
cls = nil
50.times do
  begin
    Process.spawn("true", out: 1, err: r)
  rescue IOError => e
    cls = [e.class, e.message]
  end
end
p cls
p open_fds - before

# a value past a C int: RangeError within the Fixnum range, ArgumentError beyond
[2**40, 2**63 - 1, 2**100].each do |big|
  before = open_fds
  50.times do
    begin
      Process.spawn("true", out: 1, err: big)
    rescue ArgumentError, RangeError => e
      cls = [e.class, e.message]
    end
  end
  p cls
  p open_fds - before
end

before = open_fds
50.times do
  begin
    Process.spawn("true", in: 0, out: :err, err: r)
  rescue IOError => e
    cls = [e.class, e.message]
  end
end
p cls
p open_fds - before
w.close
