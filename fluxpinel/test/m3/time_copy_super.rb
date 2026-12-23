# super from a copy hook of a plain Time
# with none, super is Time's own: it takes the time, the offset and the zone
# of its argument, which must be a Time
def shown_time
  t = yield
  p [t.to_i, t.nsec, t.utc_offset, t.utc?]
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

class Later < Time; end
class Time
  def initialize_dup(other) = super($from)
  def initialize_clone(other, freeze: nil) = super($from)
end
[Time.at(9), Time.at(9, 5, :nanosecond), Time.at(9).utc, Time.at(9, in: "+05:30"), Later.at(9), nil, "x"].each do |from|
  $from = from
  shown_time { Time.at(7).dup }
  shown_time { Time.at(7).clone }
end
class Time
  def initialize_dup(other) = super(self)
end
shown_time { Time.at(7).dup }
class Time
  def initialize_dup(other)
    super(Time.at(9))
    super(Time.at(10))
  end
end
shown_time { Time.at(7).dup }

# super reaches the initialize_copy of the program once, with the original
$log = []
class Time
  def initialize_dup(other) = super
  def initialize_clone(other, freeze: nil) = super
  def initialize_copy(other) = $log << [other.equal?($orig), other.to_i]
end
$orig = Time.at(7)
$orig.dup
$orig.clone
p $log
