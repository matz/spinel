# A reader's empty ivar handed to a helper that pushes into it and also
# keeps it in a global: a String pushed through the global reaches it.
class A
  attr_reader :xs

  def initialize
    @xs = []
  end
end

def keep(list)
  list << 1
  $kept = list
end

a = A.new
keep(a.xs)
$kept << "s"
p a.xs
