# `method` of a name nothing answers raises NameError on an exception however it is held: typed in a block, made by
# `new` and boxed, or rescued as the program's own class. A method it has is still captured.
class E < StandardError
  def own = :own
end

def t
  p yield
rescue NameError => x
  puts x.class, x.message
end

begin
  raise E
rescue StandardError => e
  [1].each { t { e.method(:gone).call } }
  [1].each { t { e.method(:own).call } }
  t { -> { e.method(:gone).call }.call }
end

begin
  raise E
rescue E => e
  t { e.method(:gone).call }
  t { e.method(:own).call }
end

x = [E.new("boom"), 1][ARGV.size]
t { x.method(:gone).call }
t { x.method(:own).call }
t { x.method(:message).call }
[x].each { |y| t { y.method(:gone).call } }

a = ArgumentError.new("bad")
t { a.method(:gone).call }
[1].each { t { a.method(:message).call } }
