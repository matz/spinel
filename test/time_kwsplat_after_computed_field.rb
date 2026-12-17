# Time's keyword constructors with a ** operand after a positional that
# runs code: the positional is held in its turn and the keywords stay keywords.
def rooted(**opts) = Time.public_send(:new, 2024, 3, [4, nil][0], **opts)
p rooted(in: "+01:00").utc_offset
p rooted.day
$log = []
def f(x) = ($log << x; x)
def g(**o) = ($log << :h; o)
def made(**opts) = Time.new(f(2024), f(3), f(5), **g(**opts))
t = made(in: "+02:00")
p [t.year, t.month, t.day, t.utc_offset], $log
def at_of(**o) = Time.at([0, nil][0], **o)
p at_of(in: "+03:00").utc_offset
def nd(**o) = Time.new([2024, "x"][0], 1, 1, **o)
begin
  nd(zone: 1)
rescue ArgumentError => e
  p e.message
end
p Time.send(:new, 2020, [6, nil][0], **{in: "-05:00"}).utc_offset
