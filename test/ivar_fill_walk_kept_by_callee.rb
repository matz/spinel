# An empty [] ivar handed directly to a helper that pushes into it and
# walks it, then to a method that keeps it in a global: a String pushed
# through the global reaches the ivar.
$g = nil
class C
  def initialize; @items = []; end
  def run
    add(@items, 1)
    keep(@items)
    $g << "s"
    p @items
  end
  def add(l, v)
    l.each { |x| x }
    l << v
    nil
  end
  def keep(a)
    $g = a
    nil
  end
end
C.new.run
