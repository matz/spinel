# A call that passes its arguments on (`go(*a)`) with a block, on a self
# whose subclasses run another method: it runs the version that stands when
# it is made, for each class, and not the last one the program defines.
class G
  def run(*a)
    acc = []
    go(*a) { |x| acc << x; nil }
    acc
  end
  def go(n = 1)
    return :old unless block_given?
    yield n
  end
end
class A < G; end
class B < G
  def go(n = 5)
    return :b unless block_given?
    yield n * 10
  end
end
p A.new.run, A.new.run(3), B.new.run, B.new.run(2)
class G
  def go(n = 2, m = 3)
    return self.dup unless block_given?
    i = 0
    while true
      i += 1
      break i if i > n
      yield i * m
    end
  end
end
p A.new.run, A.new.run(3), A.new.run(1, 7), B.new.run, G.new.run(2)

# the same, of a method no version of which stands yet
class Late
  def run(*a, **k)
    acc = []
    go(*a, **k) { |x| acc << x; nil }
    acc
  end
end
class LateA < Late
  def go(n = 4)
    return :a unless block_given?
    yield n
  end
end
class LateB < Late; end
p LateA.new.run
begin
  LateB.new.run
rescue NoMethodError => e
  puts e.message
end
class Late
  def go(n = 1)
    return self.dup unless block_given?
    yield n
    yield n + 1
  end
end
p LateA.new.run(9), LateB.new.run, LateB.new.run(5)
