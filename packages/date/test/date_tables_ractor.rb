require "date"

def formatted_dates
  date = Date.parse("2001-Feb-03")
  dt = DateTime.strptime("2001-02-03T04:05:06+0900", "%FT%T%z")
  [date.to_s, dt.to_s, DateTime.strptime("04:05:06 JST", "%T %Z").zone, DateTime.new(2001, 2, 3).to_s]
end

if defined?(Ractor)
  actor = Object.const_get(:Ractor)
  p actor.new { formatted_dates }.value
  p formatted_dates
  p actor.new { formatted_dates }.value
else
  3.times { p formatted_dates }
end
