# descend, ascend and each_filename walk the path as it is written, "." names
# and repeated separators included, and cleanpath(true) keeps "..".
require "pathname"

["a//b/", "./a", "./a/./b", "../a", "/", "//a//b", "/a/b", "a", ".", "", "a/../b"].each do |s|
  x = Pathname.new(s)
  p x
  puts "  descend  #{x.descend.map(&:to_s).inspect}"
  puts "  ascend   #{x.ascend.map(&:to_s).inspect}"
  puts "  names    #{x.each_filename.to_a.inspect}"
end

["a/./b/", "a/../b", "a/b/.", "a/b/..", "//a/.", "/../../a/", "/..", "", ".", "./", "a//b/../", "..", "../."].each do |s|
  x = Pathname.new(s)
  puts "#{s.inspect} #{x.cleanpath.to_s.inspect} #{x.cleanpath(true).to_s.inspect} #{x.cleanpath(false) == x.cleanpath}"
end
