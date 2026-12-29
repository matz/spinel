# IO#fcntl, sysseek, flock, advise and ioctl check their argument count on
# typed and boxed handles and accept multiple splats.
def try(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

f = File.open(__FILE__)
st = File.stat(__FILE__)
r, w = IO.pipe
nf = ARGV.size > 0 ? f : nil
e = []
x = [f, 1][ARGV.size]
xs = [st, 1][ARGV.size]
xp = [r, 1][ARGV.size]
xn = [1, f][ARGV.size]

# typed IO: zero and over-arity calls
try("t fcntl()") { f.fcntl() }
try("t fcntl(3)") { f.fcntl(1, 0, 0) }
try("t sysseek()") { f.sysseek() }
try("t sysseek(3)") { f.sysseek(0, 0, 0) }
try("t ioctl()") { f.ioctl() }
try("t ioctl(3)") { f.ioctl(1, 0, 0) }
try("t flock()") { f.flock() }
try("t flock(2)") { f.flock(File::LOCK_SH, 0) }
try("t advise()") { f.advise() }
try("t advise(4)") { f.advise(:normal, 0, 0, 0) }

# typed IO: multiple splats
try("t fcntl *3") { f.fcntl(*e, *[1], *e) }
try("t sysseek *3") { f.sysseek(*e, *[0], *e) }
try("t flock *2") { f.flock(*e, *[File::LOCK_SH]) }
try("t flock un") { f.flock(*e, *[File::LOCK_UN]) }
try("t advise *4") { f.advise(*e, *[:normal], *e, *e) }

# typed File::Stat, pipe, and nilable IO
try("st fcntl()") { st.fcntl() }
try("st sysseek()") { st.sysseek() }
try("st ioctl()") { st.ioctl() }
try("st flock()") { st.flock() }
try("st flock(2)") { st.flock(0, 0) }
try("st advise()") { st.advise() }
try("st advise(4)") { st.advise(:normal, 0, 0, 0) }
try("st fcntl *1") { st.fcntl(*[1]) }
try("p flock()") { r.flock() }
try("p flock(2)") { r.flock(0, 0) }
try("nil fcntl()") { nf.fcntl() }
try("nil fcntl *1") { nf.fcntl(*[1]) }
try("nil ioctl()") { nf.ioctl() }

# boxed IO without a program class defining these names
try("b fcntl()") { x.fcntl() }
try("b fcntl(3)") { x.fcntl(1, 0, 0) }
try("b sysseek()") { x.sysseek() }
try("b sysseek(3)") { x.sysseek(0, 0, 0) }
try("b ioctl()") { x.ioctl() }
try("b ioctl(3)") { x.ioctl(1, 0, 0) }
try("b flock()") { x.flock() }
try("b flock(2)") { x.flock(File::LOCK_SH, 0) }
try("b advise()") { x.advise() }
try("b advise(4)") { x.advise(:normal, 0, 0, 0) }

# boxed IO: multiple splats (more AST nodes than max arity)
try("b fcntl *3") { x.fcntl(*e, *[1], *e) }
try("b sysseek *3") { x.sysseek(*e, *[0], *e) }
try("b flock *2") { x.flock(*e, *[File::LOCK_SH]) }
try("b flock un") { x.flock(*e, *[File::LOCK_UN]) }
try("b advise *4") { x.advise(*e, *[:normal], *e, *e) }

# boxed File::Stat, pipe, and non-IO
try("bs fcntl()") { xs.fcntl() }
try("bs ioctl()") { xs.ioctl() }
try("bp flock *2") { xp.flock(*e, *[File::LOCK_SH]) }
try("bn fcntl *3") { xn.fcntl(*e, *[1], *e) }
try("bn fcntl()") { xn.fcntl() }

r.close
w.close
f.close
