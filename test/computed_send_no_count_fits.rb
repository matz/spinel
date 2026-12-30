# A send whose name is one of a few raises ArgumentError where no method of those names takes its arguments.
class One
  def c0(x) = x + 20
  def c9(x) = x + 30
  alias c8 c9
end
class Two
  def c0(x, y) = x + y
end
def try = p((yield rescue [$!.class, $!.message]))
i = ARGV.size
one = One.new
name = %i[c0 c9 c8][i]
try { one.send(name) }
try { one.send(name, 1, 2, 3) }
try { one.send(name) { 1 } }
try { one.public_send(name) }
try { one.send(name, 1) }
try { one.send([:c0, :c9][i]) }
try { one.send([:c0, :c9][i + 1], 5) }
[one, Two.new].each { |r| try { r.send(name) } }
[one, Two.new].each { |r| try { r.send(name, 1, 2) } }

# an Array's, Hash's or String's subclass, whose object is the builtin's: its own method counts too
class List < Array; def one(x) = x; end
class Sub < List; end
class Table < Hash; def one(x, y) = x; end
class Text < String; def one(x) = x; end
[List.new, Sub.new, Table.new, Text.new("q"), [], {}, "s"].each do |recv|
  begin
    recv.send([:one][ARGV.size])
  rescue ArgumentError, NoMethodError => e
    puts "#{e.class}: #{e.message}"
  end
end
