# Dispatcher bookkeeping must not send messages to these overrides.
class Array
  def empty? = false
  def size = 99
end

class Hash
  def empty? = false
end

class Source
  def original = 42
  alias pick original
  alias saved pick if ARGV.length == 0
end

x = Source.new
p x.saved
begin
  :saved.to_proc.call(x, 1, flag: 2)
rescue ArgumentError => error
  puts error.message
end
p [].empty?, [].size, {}.empty?
