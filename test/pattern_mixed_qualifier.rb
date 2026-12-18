# The qualifier sees the mixed Array itself. A successful qualifier
# leaves the failing element to explain the mismatch.
begin
  case [1, "x"]
  in Array[99, _]
    puts :unexpected
  end
rescue NoMatchingPatternError => e
  puts e.message
end

class Reject
  def self.===(x)
    puts "checking"
    false
  end
end
begin
  case [1, "x"]
  in Reject[1, _]
    puts :unexpected
  end
rescue NoMatchingPatternError => e
  puts e.message
end
