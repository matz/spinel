# The program's index method gets only the explicit call.
class Array
  def [](index)
    p index
    :custom
  end
end
class Entry
  def value = 42
end
a = [Entry.new]
p a[1], a.first.value, a.last.value, a.at(0).value
