# The later yielding version has no call here. Check the planned version.
class M
  def self.===(x) = false
end
k = M
p(case M.new; when k then :hit; else :miss; end)
class M
  def self.===(x) = yield
end

# The failure diagnostic must reuse the pin's result after a later undef.
class Pin
  def ===(x)
    puts "called"
    false
  end
end
m = Pin.new
begin
  case [1]
  in [^m] then puts "hit"
  end
rescue NoMatchingPatternError
  puts "miss"
end
class Pin
  undef_method :===
end
