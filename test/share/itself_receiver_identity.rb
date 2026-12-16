class Holder
  def initialize(s)
    @s = s
  end

  def read
    @s.itself.itself
  end
end

s = +"a"
refs = []
[s].each { |item| refs << item.itself }
Holder.new(s).read << "b"
refs.first << "c"
p s
