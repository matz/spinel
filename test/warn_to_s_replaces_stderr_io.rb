# warn renders its message before it reads $stderr, where $stderr only ever holds an IO
class M
  def to_s = ($stderr = $stdout; "swapped")
end
def swap = ($stderr = $stdout; "called")
Warning[:deprecated] = true
$stdout.sync = true
r, w = IO.pipe
$stderr = w
warn(M.new)
$stderr = w
warn(swap)
$stderr = w
warn(M.new, category: :deprecated)
$stderr = w
warn([M.new, "x"])
$stderr = w
warn("plain")
$stderr = STDERR
w.close
p r.read
