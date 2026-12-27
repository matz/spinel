# sub and gsub convert the replacement before the pattern, and once, for
# values whose class only the run time knows
class Rational
  def to_str
    puts "pattern"
    "b"
  end
end

class Rep
  def to_str
    puts "replacement"
    "z"
  end
end

def t
  p yield
rescue TypeError => e
  puts e.message
end

vals = [1r, Rep.new, 2i, nil, 5, {"b" => "h"}]
t { "abcb".sub(vals[0], vals[1]) }
t { "abcb".gsub(vals[0], vals[1]) }
t { "abcb".sub(vals[0], vals[2]) }
t { "abcb".gsub(vals[0], vals[3]) }
t { "abcb".gsub(vals[0], vals[5]) }
t { "abcb".sub(vals[4], vals[1]) }
t { "abcb".gsub(vals[4], vals[2]) }
