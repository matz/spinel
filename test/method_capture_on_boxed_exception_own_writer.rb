# A rescued exception's class of the program has its own method captured: the
# box is the builtin's for every exception, whichever class it is of.
class Wraps < StandardError
  attr_reader :list
  def list=(v)
    @list = [v]
  end
  def twice(n) = n * 2
end
begin
  raise Wraps
rescue StandardError => e
  e.method(:list=).call(6)
  p e.list
  p e.method(:twice).call(4)
end
