# A builtin `new` the call plan still refuses (a reopening of Time#initialize,
# which leaves an allocated Time uninitialized in CRuby) is refused where it
# is a rescue modifier's or a begin's value, as where it runs for its effect alone.
class Time
  def initialize(*) = nil
end
p((Time.new rescue $!.message))
x = begin
  Time.new
rescue => e
  e.message
end
p x
