# Time has no succ. Range#include? and member? compare its boundaries.
lo = Time.at(1)
hi = Time.at(3)
[lo..hi, lo...hi, hi..lo, lo..lo, lo.., ..hi, ...hi].each do |r|
  [Time.at(0), lo, Time.at(2.5), hi, Time.at(4)].each do |v|
    p [r.include?(v), r.member?(v), r.cover?(v)]
  end
end
begin
  (lo..hi).each { |t| p t }
rescue TypeError => e
  p e.class
end
