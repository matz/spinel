# A multiple assignment's attribute target on a value typed as a base class
# reaches the writer a subclass's attr_accessor makes: it was refused at
# compile time as having no writer.
class Coin
  attr_accessor :v
end

class Gold < Coin
  attr_accessor :karat
  def v=(x)
    @v = x + 1000
  end
end

class Silver < Coin
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

c = mk(0)
c.karat, z = 5, 6
p c.karat, z
c.karat, c.v = 7, 8
p c.karat, c.v
s = mk(1)
s.v, z = 3, 4
p s.v, z
begin
  s.karat, z = 1, 2
rescue NoMethodError => e
  puts e.message
end
