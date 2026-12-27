# A program's Symbol#to_proc that sends itself, as an older library defines it.
class Symbol
  def to_proc
    lambda { |x, *a| x.public_send(self, *a) }
  end
end
class P; def nm = "nm"; end
p [P.new].map(&:nm), [[1, 2]].map(&:first), { a: 1 }.map(&:last), (1..3).map(&:to_s), [3, 4].select(&:even?), [1, 2, 3].inject(&:+)
