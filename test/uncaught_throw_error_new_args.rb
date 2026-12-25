# UncaughtThrowError.new counts its arguments as CRuby does, on the
# constant and on a value, and keeps the tag, the value and the message
# the format makes of the tag.
def id(v) = v
id(5) if ARGV.size > 99
[-> { UncaughtThrowError.new }, -> { id(UncaughtThrowError).new },
 -> { UncaughtThrowError.new(1, 2, "a", 4) }, -> { id(UncaughtThrowError).new(1, 2, "a", 4) }].each do |f|
  f.call
rescue ArgumentError => e
  p e.message
end
e = UncaughtThrowError.new(:t, 5, "msg %p")
p e.class, e.tag, e.value, e.message
e = id(UncaughtThrowError).new("s", [1], "got %s")
p e.tag, e.value, e.message
begin
  throw :nope, 3
rescue UncaughtThrowError => e
  p e.tag, e.value, e.message
end
