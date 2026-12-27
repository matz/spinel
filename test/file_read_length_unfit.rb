# File.read's length is an Integer: a list or a hash raises TypeError where it runs.
def told
  yield.to_s
rescue TypeError => e
  e.message
end

puts told { File.read(__FILE__, 6) }
puts told { File.read(__FILE__, []) }
puts told { File.read(__FILE__, [1, 2]) }
puts told { File.read(__FILE__, ["a", 1]) }
puts told { File.read(__FILE__, {a: 1}) }
puts told { File.read(__FILE__, 1..2) }
