def attempt
  p yield
rescue TypeError => e
  p e.message
end

def run(k)
  a = [1, 2]
  s = %w[a b]
  m = [1, "x"]
  attempt { Array.new(a[k..]) }
  attempt { Array.new(s[k..]) }
  attempt { Array.new(m[k..]) }
  attempt { Array.new(a[k..]) { |i| i } }
end

run(1)
run(2)
run(9)
