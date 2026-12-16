# spinel: rbs-seed-run
# A boxed value reaches a parameter or an instance variable the seed types
# Mutex, Queue, SizedQueue or ConditionVariable: a value of the class
# passes, and one of another class raises TypeError, where it was read as
# that struct. nil raises TypeError too where the seed is not nilable
# (`Mutex`, not `Mutex?`). A nilable seed is the boxed value, which takes
# nil and any other value, and a method nil has not raises NoMethodError,
# as in CRuby. A method's return value is checked the same way.
# CRuby, which reads no seed, runs the method on it; the signature is the
# program's contract here.
class ThreadSeedBox
  def lock(m) = m.synchronize { m.owned? }
  def size(q) = q.size
  def cap(q) = q.max
  def signal(cv) = cv.signal
  def maybe(m) = m
  def set_lock(x)
    @lock = x
  end
  def keep(cv)
    @cv = cv
  end
  def set_q(x)
    @q = x
  end
  def cv_class = @cv.class
  def q_size = @q.size
  def get_m(x) = x
  def get_cv(x) = x
end

def try
  p yield
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

vals = [Mutex.new, Queue.new, ConditionVariable.new, SizedQueue.new(2), "str", nil]
b = ThreadSeedBox.new
try { b.lock(vals[0]) }
try { b.lock(vals[1]) }
try { b.size(vals[3]) }
try { b.size(vals[4]) }
try { b.keep(vals[2]); b.cv_class }
try { b.keep(vals[1]); b.cv_class }
try { b.keep(vals[5]); b.cv_class }
try { b.set_q(vals[1]); b.q_size }
try { b.set_q(vals[0]); b.q_size }
try { b.lock(vals[5]) }
try { b.size(vals[5]) }
try { b.cap(vals[5]) }
try { b.cap(vals[3]) }
try { b.signal(vals[5]) }
try { b.signal(vals[2]).class }
try { b.maybe(vals[5]) }
try { b.set_lock(vals[5]) }
try { b.set_lock(vals[0]).class }
try { b.set_q(vals[5]); b.q_size }
try { b.get_m(vals[0]).class }
try { b.get_m(vals[5]) }
try { b.get_m(vals[1]) }
try { b.get_cv(vals[5]) }
