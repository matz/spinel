# true, false and nil have no <=> of their own: the one the program gives
# Object answers for them, typed as that method answers.
class Object
  def <=>(o); 1; end
end
p(false <=> false)
p(true <=> 1)
p(true <=> nil)
p(nil <=> nil)
p(nil <=> 1)
p(nil <=> "a")
t = 1 > 0
r = (t <=> t)
p r + 1
t <=> false
p(t.<=>(!t))
puts "one" if (t <=> false) == 1
x = [true, nil, false]
x.each { |v| p(v <=> true) }
b = false
f = -> { b <=> true }
p f.call
class Flag
  attr_accessor :on
  def initialize(on)
    @on = on
  end

  def against(o)
    @on <=> o.on
  end
end
p Flag.new(true).against(Flag.new(false))
p(Flag.new(true).on <=> true)
$g = true
p($g <=> $g)
p(true.send(:<=>, false))
# (a class with one of its own keeps it)
p(1 <=> 2, "b" <=> "a", :a <=> :b, 1 <=> "a", [1, 2] <=> [2, 3])
p(Object.new <=> 3)
