# Hash comparison reaches the version of == live at the comparison.
p({x: 1} <=> {x: 2})
class Hash
  def ==(other)
    puts :first
    false
  end
end
p({x: 1} == {x: 1})
p({x: 1} <=> {x: 1})
class Hash
  def ==(other)
    puts :second
    true
  end
end
p({x: 1} <=> {x: 1})
