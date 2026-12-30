# A key's own hash method runs while IO.popen builds its options, and it may
# start a spawn of its own: an own hash or eql? turns the key check off, so
# IO.popen still takes its IO options.
class K
  def hash
    unless $spawned
      $spawned = true
      Process.wait(Process.spawn("sh", "-c", "exit 0"))
    end
    7
  end
  def eql?(o) = equal?(o)
end
p IO.popen("echo hi", **{ K.new => STDERR, binmode: true }, &:read)
D = Data.define(:a)
p D.new(1).a
