# Hour 24 is the next midnight, and takes no minute or second.
require "time"
p Time.utc(2014, 7, 1, 24), Time.new(2014, 12, 31, 24, 0, 0, "+00:00")
[-> { Time.utc(2014, 7, 1, 24, 1) }, -> { Time.gm(2014, 7, 1, 24, 0, 1) }, -> { Time.new(2014, 7, 1, 24, 59, 59, "+02:00") },
 -> { Time.local(2014, 7, 1, 24, 0, 5) }, -> { Time.parse("2014-07-01T24:59:59GMT") }].each do |f|
  p f.call
rescue ArgumentError => e
  puts e.message
end
