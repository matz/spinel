# A Queue takes a non-blocking flag where an Array takes a count.
def read(k)
  q = Queue.new
  q.push(1)
  q.push(2)
  x = [q, [3, 4, 5]][k]
  p x.pop(1)
  p x.shift(1)
  p x.size
  begin
    p x.pop(1)
  rescue => e
    p e.class
  end
end
read(ARGV.size)
read(ARGV.size + 1)
