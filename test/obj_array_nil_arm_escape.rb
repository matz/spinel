# A table of one class which a method returns beside nil leaves the method
# boxed, so a caller's push of another class is taken.
class Item
  attr_reader :v
  def initialize(v) = @v = v
end
class Other
  def v = 99
end
def show(a) = p(a.map(&:v), a.size, a.class)

def mk = [Item.new(1), Item.new(2)]
def get(f) = (mk if f)
def branch(f)
  if f
    mk
  end
end
def guard(f)
  mk unless !f
end
def chain(f) = (get(f) if f)
def held(f)
  x = get(f)
  x
end
def rescued(f)
  begin
    mk if f
  rescue ArgumentError
    nil
  end
end

f = ARGV.empty?
[get(f), branch(f), guard(f), chain(f), held(f), rescued(f)].each { |a| a << Other.new; show(a) }

r = get(f)
r << Other.new
show(r)
p get(!f), branch(!f)
