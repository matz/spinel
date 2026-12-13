# One runtime handle can select a yielding or a plain method. Only the
# chosen method runs the block. The fallback keeps the builtin's block.
class IO
  def probe(n)
    yield n
  end
end

class File
  def probe(n) = n + 4

  def each_line
    yield "file"
  end
end

p STDOUT.probe(2) { |n| "v=#{n}" }
File.open(__FILE__) do |f|
  p f.probe(2) { raise "wrong arm" }
  f.each_line { |line| puts line }
end

r, w = IO.pipe
w.puts "pipe"
w.close
r.each_line { |line| puts line }
r.close
