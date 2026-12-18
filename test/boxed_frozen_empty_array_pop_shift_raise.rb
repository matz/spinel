# pop and shift on a frozen empty Array held boxed: the modify check runs
# ahead of the empty one, so they raise FrozenError.
a = [1.5]
a.pop
a.freeze
x = a
x = "s" if ARGV.size > 99
begin
  x.pop
  puts "no raise"
rescue FrozenError => e
  puts e.message
end
def boxed(a)
  x = a
  x = "s" if ARGV.size > 99
  x
end
[[1.5], [1], ["q"], [:sym], [[1]]].each do |init|
  a = init.dup
  a.pop
  a.freeze
  [:pop, :shift].each do |m|
    x = boxed(a)
    begin
      p x.send(m)
      puts "no raise"
    rescue FrozenError => e
      puts e.message
    end
  end
  y = boxed(a)
  p((y.pop rescue $!.class), (y.shift rescue $!.class))
end
e = [].freeze
z = boxed(e)
p((z.pop(1) rescue $!.class))
