class Mine < Array
  def [](i) = "sub"
end

class Re5
  def initialize
    @a = Mine.new
  end

  def run
    @a.push(1)
    @a.push(@a[0])
    @a
  end
end

p Re5.new.run
