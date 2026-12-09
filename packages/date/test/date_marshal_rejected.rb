require "date"

date = Date.new(2024, 1, 2)
date.year
begin
  date.marshal_load([])
rescue TypeError
  p date.jd, date.year, date.month, date.day, date.start
end

time = DateTime.new(2024, 1, 2, 3, 4, 5.25, "+02:00")
time.year
begin
  time.marshal_load([])
rescue TypeError
  p time.jd, time.year, time.month, time.day
  p time.hour, time.min, time.sec, time.sec_fraction, time.offset, time.start
end

fresh_date = Date.allocate
fresh_date.marshal_load(date.marshal_dump)
p fresh_date == date
fresh_time = DateTime.allocate
fresh_time.marshal_load(time.marshal_dump)
p fresh_time == time, fresh_time.offset, fresh_time.sec_fraction

class InvalidStart
  def to_f
    raise TypeError, "invalid start"
  end
end

begin
  date.marshal_load([0, 2460000, 0, 0, 0, InvalidStart.new])
rescue TypeError
  p date.jd, date.year
end
begin
  time.marshal_load([0, 2460000, 0, 0, 0, InvalidStart.new])
rescue TypeError
  p time.jd, time.year, time.hour, time.sec_fraction, time.offset
end
