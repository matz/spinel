module M
  attr_reader :x
  protected :x
end
module P
  attr_reader :y
  private :y
end
class C
  include M if ARGV.empty?
  def initialize; @x = 1; @y = 2; end
end
class E
  include P if ARGV.empty?
  def initialize; @y = 2; end
end
p((C.new.x rescue $!.class))
p((E.new.y rescue $!.class))
