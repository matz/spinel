# A method that forwards its &block to a builtin iterator and also hands
# it on, as itself, to a recursive call of its own.
def fd(a, n, &block)
  return a.index(&block) if n == 0
  fd(a, n - 1, &block)
end

def fa(a, n, &)
  return a.index(&) if n == 0
  fa(a, n - 1, &)
end

def fm(a, n, &block)
  return a.map(&block) if n == 0
  fm(a, n - 1, &block)
end

class Finder
  def find_down(a, n, &block)
    return a.index(&block) if n == 0
    find_down(a, n - 1, &block)
  end
end

class Array
  def find_down(n, &block)
    return index(&block) if n == 0
    find_down(n - 1, &block)
  end
end

p fd([6, 7, 8], 3) { |x| x > 6 }
p fd([6, 7, 8], 0) { |x| x > 7 }
p fd([6, 7, 8], 2).class
p fa([6, 7, 8], 3) { |x| x > 6 }
p fm([6, 7, 8], 2) { |x| x * 2 }
p Finder.new.find_down([6, 7, 8], 3) { |x| x > 6 }
p [6, 7, 8].find_down(3) { |x| x > 6 }
p [6, 7, 8].find_down(1) { |x| x == 8 }
