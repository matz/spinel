# puts and print of a splat by a bare call reach an object that has only a write, beside a StringIO in $stdout
require 'stringio'
class Wr
  def write(*s) = STDOUT.write(*s.map { |x| x.to_s.upcase })
end
def pu(*a) = puts(*a)
def pr(*a) = print(*a)
def ex(*a) = $stdout.print(*a)
[StringIO.new, STDOUT, Wr.new].each do |o|
  $stdout = o
  x = [pu('a', [1, ["b"]], nil), pu, pr('c', 2, nil, "\n")]
  $stdout = STDOUT
  p x
  p o.string if o.is_a?(StringIO)
end
$stdout = Wr.new
begin
  ex 1
rescue NoMethodError => e
  STDOUT.puts e.message
end
$stdout = STDOUT
