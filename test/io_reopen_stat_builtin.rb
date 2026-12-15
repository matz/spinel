class IO
  def size
    yield 7
  end
  def file?
    yield :stream
  end
end
def measure(io) = io.size { |n| n }
s = File.stat(__FILE__)
p s.size { |n| n } == File.size(__FILE__)
File.open(__FILE__) do |f|
  p f.size { |n| n } == File.size(__FILE__)
  p f.size == File.size(__FILE__)
  p measure(f) == File.size(__FILE__)
end
p measure(s) == File.size(__FILE__)
p measure(STDOUT)
p STDOUT.size { |n| n }
p s.file? { raise "not a stream" }
p STDOUT.file? { |kind| kind }
