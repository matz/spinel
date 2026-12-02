# Kernel#Array takes the Array its argument's to_ary or to_a answers; an
# answer that is no Array and not nil is the TypeError of the conversion, as
# in CRuby, whether the class is known at the call or the argument arrives
# through a parameter.
class BadAry
  def to_ary; "x"; end
end
class BadA
  def to_a; 7; end
end
class NilAry
  def to_ary; nil; end
  def to_a; ["a"]; end
end
class Good
  def to_ary; [1, 2]; end
end
def through(o)
  Array(o)
end
tries = [-> { Array(BadAry.new) }, -> { Array(BadA.new) }, -> { through(BadAry.new) }, -> { through(BadA.new) }]
tries.each do |f|
  begin
    p f.call
  rescue TypeError => e
    puts e.class
  end
end
p Array(NilAry.new)
p Array(Good.new)
p through(NilAry.new)
p through(Good.new)
begin
  Array(BadAry.new)
  puts "no raise"
rescue TypeError
  puts "TypeError (value unused)"
end
def maybe(o = nil)
  Array(o)
end
begin
  p maybe(BadAry.new)
rescue TypeError => e
  puts e.class
end
p maybe(Good.new)
p maybe
