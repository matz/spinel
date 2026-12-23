# upto and downto of a subclass, reached through a computed public_send in
# the parent class, run the subclass's method
class Page
  def lit(n, a) = public_send(n, *a) { |x| [x, 1] }
end

class Home < Page
  def upto(t) = block_given? ? yield(t) : "u#{t}"
  def downto(t) = block_given? ? yield(t) : "d#{t}"
end

p Home.new.lit("upto", [4])
p Home.new.lit("downto", [5])
p((Home.new.lit("upto", [4, 5]) rescue $!.class))
p((Page.new.lit("upto", [4]) rescue $!.class))
