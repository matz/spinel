class IO
  def size
    yield 7
  end
end

f = File.open(__FILE__)
p f.size == File.size(__FILE__)

class File
  def size
    9
  end
  remove_method :size
end

p f.size { |n| n }
p f.public_send(:size) { |n| n }
f.close
