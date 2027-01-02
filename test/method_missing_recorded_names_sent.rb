# A method_missing that keeps the names it is handed, for another method of the
# class to send: each name of a chain of such calls is one the send reaches.
class Recorder
  def initialize = @calls = []
  def method_missing(name, *args, &blk)
    @calls << [name, args, blk]
    self
  end
  def respond_to_missing?(*) = true
  def replay(target) = @calls.reduce(target) { |t, (n, a, b)| t.public_send(n, *a, &b) }
end
r = Recorder.new.select { |x| x.to_i.odd? }.map { |x| x * 2 }.first(2)
p r.replay([1, 2, 3, 5]), r.replay(1..9)
p Recorder.new.upcase.center(9, "*").sub("B") { |m| m.downcase }.replay("abc")
p Recorder.new.reverse.first(1).replay([1, 2, 3])

# one kept by an instance variable
class Last
  def method_missing(name, *args)
    @name = name
    @args = args
    self
  end
  def respond_to_missing?(*) = true
  def on(target) = target.__send__(@name, *@args)
end
p Last.new.size.push(3).on([1, 2]), Last.new.fetch(1).on([7, 8])
begin
  Last.new.size.chomp("x").on([1])
rescue NoMethodError => e
  puts e.message
end

# kept by a Hash's store, or by another call that puts it by
class Table
  def initialize = @calls = {}
  def method_missing(name, *args)
    @calls[name] = args
    self
  end
  def respond_to_missing?(*) = true
  def replay(target) = @calls.reduce(target) { |t, (n, a)| t.public_send(n, *a) }
end
p Table.new.rjust(6, ".").swapcase.tr("B", "b").replay("abc"), Table.new.rotate(1).last(2).replay([1, 2, 3])
class Names
  def initialize = @names = []
  def method_missing(name)
    @names.append(name)
    self
  end
  def respond_to_missing?(*) = true
  def replay(target) = @names.reduce(target) { |t, n| t.public_send(n) }
end
p Names.new.succ.next.chop.replay("az"), Names.new.minmax.sum.pred.replay([4, 9])
