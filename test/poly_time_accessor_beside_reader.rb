# A call of a Time accessor on a value that may be a Time or an object of a
# program class with a reader of that name (attr_reader, a Struct or a Data
# member) answers the Time's own accessor for the Time.
class CompactDate
  attr_reader :day

  def initialize(day)
    @day = day
  end
end

StructHour = Struct.new(:hour)
DataSec = Data.define(:sec)

def encode(time)
  time.day - 1
end

def hours(x)
  x.hour + 1
end

def secs(x)
  x.sec * 2
end

t = Time.utc(2025, 1, 6, 12, 30, 7)
p encode(t)
p encode(CompactDate.new(9))
p hours(t)
p hours(StructHour.new(3))
p secs(t)
p secs(DataSec.new(sec: 4))
p encode(CompactDate.new(nil)) rescue p $!.class
