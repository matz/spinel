# fcntl, sysseek, flock and advise of an IO found at run time, in a program
# where a class has a method of that name too (its own, or Tempfile's).
class Wrap
  def fcntl(cmd, arg = 0) = "fcntl #{cmd} #{arg}"
  def sysseek(off, whence = 0) = "sysseek #{off} #{whence}"
  def flock(op) = "flock #{op}"
  def advise(kind, off = 0, len = 0) = "advise #{kind} #{off} #{len}"
end

def try
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

F_GETFD = 1
F_SETFD = 2
r, w = IO.pipe
f = File.open(__FILE__)
[f, Wrap.new].each do |io|
  try { io.fcntl(F_GETFD) }
  try { io.fcntl(F_SETFD, 0) }
  try { io.fcntl(F_GETFD, 0) }
  try { io.sysseek(5) }
  try { io.sysseek(2, IO::SEEK_CUR) }
  try { io.flock(File::LOCK_SH) }
  try { io.flock(File::LOCK_UN) }
  try { io.advise(:normal) }
  try { io.advise(:sequential, 0, 10) }
end

# a splat, a count that does not fit, and an argument of another kind
one = [F_GETFD]
two = [1, IO::SEEK_SET]
[f, Wrap.new].each do |io|
  try { io.fcntl(*one) }
  try { io.sysseek(*two) }
  try { io.flock(*two) }
  try { io.fcntl("x") }
end
try { [f, Wrap.new][0].advise("normal") }

# a pipe has no flock, and a value of another class none of them
[r, 3, nil, "s"].each { |x| try { x.flock(8) } }
[3, nil].each { |x| try { x.fcntl(1) } }

# as statements
[r, w, Wrap.new].each { |io| io.fcntl(F_SETFD, io.fcntl(F_GETFD).to_i) }
p r.fcntl(F_GETFD), w.fcntl(F_GETFD)

# a held lock answers false where the program's own answers an Integer
class Count
  def flock(op) = op
end
g = File.open(__FILE__)
f.flock(File::LOCK_EX)
[g, Count.new].each { |io| p io.flock(File::LOCK_EX | File::LOCK_NB) }
f.flock(File::LOCK_UN)

# whence as a Symbol, bounds of nil, an advice of no name, and the arguments
# of fcntl that are no Integer
class Loud
  def to_int = (puts("to_int"); 0)
end
[f, Wrap.new].each do |io|
  try { io.sysseek(2, :SET) }
  try { io.sysseek(1, :CUR) }
  try { io.sysseek(0, :NONE) }
  try { io.sysseek(0, nil) }
  try { io.advise(:normal, nil) }
  try { io.advise(:normal, 0, nil) }
  try { io.advise(:willneed, Loud.new, Loud.new).to_s[0, 6] }
  begin
    puts io.advise(:none, Loud.new)[0, 11]
  rescue NotImplementedError => e
    puts "#{e.class}: #{e.message}"
  end
  try { io.fcntl(F_SETFD, true) }
  try { io.fcntl(F_GETFD) }
  try { io.fcntl(F_SETFD, false) }
  try { io.fcntl(F_GETFD, nil) }
end

# the error of the system (macOS has no such call, and there nothing is raised)
def refused(want, message)
  yield
  RUBY_PLATFORM.include?("darwin")
rescue SystemCallError => e
  e.class == want && e.message == message
end
path = __FILE__
[[f, 0], [Wrap.new, 1]].each do |io, own|
  next p(io.advise(:normal, 0, -1)) if own == 1
  p refused(Errno::EINVAL, "Invalid argument - #{path} (0, -1, normal)") { io.advise(:normal, 0, -1) }
end
p refused(Errno::EINVAL, "Invalid argument - #{path} (2, -3, random)") { File.open(path) { |g| g.advise(:random, 2, -3) } }
p refused(Errno::ESPIPE, "Illegal seek -  (0, 0, normal)") { [r, Wrap.new][0].advise(:normal) }
