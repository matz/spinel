require "date"

def finalize(date)
  frozen = date.freeze
  p frozen.equal?(date)
  p [frozen.frozen?, frozen.year]
end

finalize(Date.jd(2451944))
finalize(DateTime.jd(2451944))
