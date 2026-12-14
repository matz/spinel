class IO
  def size
    yield 7
  end
  def file?
    yield :stream
  end
end
s = File.stat(__FILE__)
p s.size { |n| n } == File.size(__FILE__)
p STDOUT.size { |n| n }
p s.file? { raise "not a stream" }
p STDOUT.file? { |kind| kind }
