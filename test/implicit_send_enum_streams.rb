# Receiverless sends of Enumerable's methods stream and forward their arguments
# to #each as the written calls do, though no such call is written.
class Forward
  include Enumerable
  def each(n = 1)
    yield n
    yield n + 1
    self
  end
  def go = send(:each_entry, 2) { |x| p x }
end
p Forward.new.go.class

class Stream
  include Enumerable
  def each
    puts "a"; yield 1
    puts "b"; yield 2
    puts "c"; yield 3
    self
  end
  def go = send(:each_slice, 1) { |x| p x; break }
  def sel = __send__(:map) { |x| p x; x }
end
Stream.new.go
p Stream.new.sel
