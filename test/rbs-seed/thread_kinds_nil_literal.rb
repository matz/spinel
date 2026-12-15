# spinel: rbs-seed-run
# A nil literal reaches a parameter the seed types Mutex, Queue,
# ConditionVariable, Time or IO as a boxed nil does: TypeError where the seed
# is not nilable, where the call was compiled with the handle as NULL and
# the method read it. A nilable seed (`Mutex?`) takes the nil. CRuby, which
# reads no seed, raises NoMethodError from the method; the signature is the
# program's contract here.
class NilLitBox
  def lock(m) = m.synchronize { m.owned? }
  def size(q) = q.size
  def signal(cv) = cv.signal
  def year(t) = t.year
  def close(io) = io.close
  def maybe(m) = m
end

box = NilLitBox.new
[-> { box.lock(nil) }, -> { box.size(nil) }, -> { box.signal(nil) },
 -> { box.year(nil) }, -> { box.close(nil) }].each do |f|
  begin
    f.call
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end
p box.maybe(nil)
p box.lock(Mutex.new)
