# spinel: gc-stress
class Source
  def to_ary
    puts "converted"
    [1, 2]
  end
end
def source
  puts "evaluated"
  Source.new
end

begin
  p [0].freeze.concat(source)
rescue FrozenError
  puts "frozen"
end
a = [0]
p a.concat(source).equal?(a)
p a
class Source
  def to_ary(v) = [v]
end
begin
  p [0].concat(source)
rescue ArgumentError => error
  p error.message
end
begin
  p [0].freeze.concat(source)
rescue FrozenError
  puts "frozen"
end
