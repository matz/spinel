# A key's own hash method runs while IO.popen builds its options, and it may
# start a spawn of its own. That spawn checks its keys, and IO.popen's own
# spawn still takes its IO options.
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
class V < Gem::Version
  def canonical_segments
    Process.wait(spawn("true"))
    super
  end
end
p IO.popen("echo ho", **{ V.new("1") => STDERR, binmode: true }, &:read)
begin
  spawn("sh", "-c", "echo ran", bogus: 1)
rescue ArgumentError => e
  puts "spawn: #{e.message}"
end
