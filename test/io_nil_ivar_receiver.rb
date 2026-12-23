# An IO method called on an instance variable that holds no IO yet (nil)
# raises the NoMethodError of a call on nil (a Kernel private name as
# private), not the IOError of a closed stream; a closed IO keeps its
# IOError, and a method nil has answers as nil's.

class Writer
  def attach = (@io = $stdout)
  def put_line = @io.puts("line")
  def write_x = @io.write("x")
  def print_x = @io.print("x")
  def flush_it = @io.flush
  def closed = @io.closed?
  def append = (@io << "x")
  def number = @io.fileno
  def text = @io.to_s
end

w = Writer.new
%i[put_line write_x print_x flush_it closed append number].each do |m|
  begin
    w.send(m)
    puts "#{m}: no error"
  rescue NoMethodError => e
    puts "#{m}: #{e.message}"
  rescue IOError => e
    puts "#{m}: IOError #{e.message}"
  end
end
p w.text

w.attach
w.put_line
p w.number

r, wr = IO.pipe
wr.close
begin
  wr.write("x")
rescue IOError => e
  puts "closed: #{e.message}"
end
begin
  wr.puts("x")
rescue IOError => e
  puts "closed: #{e.message}"
end
r.close
