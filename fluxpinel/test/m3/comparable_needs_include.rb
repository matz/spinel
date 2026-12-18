# <, <=, >, >=, between? and clamp come from Comparable: a class with a <=>
# that does not include it has none of them.
class Foo
  def <=>(other) = 0
end
class Bar; end
class Cmp
  include Comparable
  def <=>(other) = -1
end
[Foo.new, Bar.new, Cmp.new].each do |o|
  [:<, :<=, :>, :>=, :between?, :clamp].each do |m|
    args = m == :between? || m == :clamp ? [1, 2] : [3]
    begin
      r = o.__send__(m, *args)
      puts "#{o.class} #{m}: #{r.inspect}"
    rescue NoMethodError
      puts "#{o.class} #{m}: NoMethodError"
    rescue => e
      puts "#{o.class} #{m}: #{e.class}"
    end
  end
end
f = Foo.new
begin
  p(f < 3)
rescue NoMethodError => e
  puts e.message
end
begin
  p(f.<(3))
rescue NoMethodError => e
  puts e.message
end
