# A zip of a Lazy held as a value reads an argument of any kind, an endless one a value at a time.
z = [1, 2].lazy.zip((1..).lazy.map { |x| x * 2 })
u = [1, 1].lazy.uniq
p z.to_a, u.to_a
y = [1, 2, 3].lazy.zip((1..).lazy.select(&:even?), "a".., [7])
p y.first(2), y.to_a

class Src
  include Enumerable
  def each
    yield 5
    yield 6
  end
end
z = [1, 2, 3].lazy.zip(Src.new, { a: 1 }, "b".."c")
p z.to_a
begin
  p [1].lazy.uniq.zip(3).to_a
rescue TypeError => e
  puts e.message
end
