def record(value)
  p value
  value
end

def run
  yield(record(1), *record([2]), k: record(3))
rescue LocalJumpError => e
  p e.message
end

def failing
  yield(raise ArgumentError, "argument")
rescue ArgumentError, LocalJumpError => e
  p e.class, e.message
end

run
failing
run { |a, b, k:| p [a, b, k] }
