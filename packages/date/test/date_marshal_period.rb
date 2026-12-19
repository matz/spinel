require "date"

date = Date.allocate
date.marshal_load([-1, 170076660, 0, 0, 0, 2299161.0])
puts date
p date.marshal_dump[0, 2]

dt = DateTime.allocate
dt.marshal_load([-1, 213447716, 84600, 500000000, 3600, 2299161.0])
puts dt.iso8601(3)
p dt.marshal_dump[0, 2]

begin
  date.marshal_load([1.5, 0, 0, 0, 0, 2299161.0])
rescue TypeError
  puts "invalid cycle"
end
puts date
