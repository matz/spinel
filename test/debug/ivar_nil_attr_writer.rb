# Built with -g (cli-opts-test): a debug build raises CRuby's NoMethodError,
# with the writer's name, for an attribute write through an ivar a setup
# method has not assigned yet, in statement and in value position, as it
# does for the read; the store itself must not run.
class Point
  attr_accessor :x
  def initialize; @x = 0; end
end

S = Struct.new(:a)

class Box
  def setup
    @pt = Point.new
    @s = S.new(1)
  end

  def put_stmt
    @pt.x = 5
    :after
  end

  def put_value = (@pt.x = 6)
  def bump = (@pt.x += 1)
  def put_member = (@s.a = 7)
end

b = Box.new
%i[put_stmt put_value bump put_member].each do |m|
  begin
    p b.send(m)
  rescue NoMethodError => e
    puts "NoMethodError: #{e.message}"
  end
end
begin
  b.put_stmt
rescue NoMethodError => e
  puts "direct: #{e.message}"
end
b.setup
p b.put_stmt
p b.put_value
p b.bump
p b.put_member
