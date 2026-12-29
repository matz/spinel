# Multi-splat calls to fcntl, sysseek, flock and advise on a boxed IO beside
# a program class defining those methods.
class Wrap
  def fcntl(*a) = "wrap_fcntl"
  def sysseek(*a) = "wrap_sysseek"
  def flock(*a) = "wrap_flock"
  def advise(*a) = "wrap_advise"
end

def try(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

f = File.open(__FILE__)
e = []
[f, Wrap.new].each do |io|
  try("fcntl *3") { io.fcntl(*e, *[1], *e) }
  try("sysseek *3") { io.sysseek(*e, *[0], *e) }
  try("flock *2") { io.flock(*e, *[File::LOCK_SH]) }
  try("flock un") { io.flock(*e, *[File::LOCK_UN]) }
  try("advise *4") { io.advise(*e, *[:normal], *e, *e) }
  try("fcntl()") { io.fcntl() }
  try("fcntl(3)") { io.fcntl(1, 0, 0) }
end
f.close
