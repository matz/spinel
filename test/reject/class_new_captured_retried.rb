# A `retry` runs the block again, and the class body it would become runs once.
# spinel: reject-subclass: block that captures outer locals
seen = 1
tries = 0
begin
  tries += 1
  Class.new { puts seen }
  raise "again" if tries == 1
rescue RuntimeError
  retry
end
