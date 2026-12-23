# break in a block given to a yielding method of a reopened builtin class
# (run as its proc form), in value position
class String
  def block_mutation = yield(self)
  def twice
    r = yield(self)
    yield(r)
  end
  def guarded
    yield(self)
  ensure
    puts "ensure #{self}"
  end
end
class Array
  def each_twice
    each { |e| yield e; yield e }
    :done
  end
end
p "a".twice { |x| x + "!" }
p "b".twice { |x| break x.upcase if x.size > 1; x + "?" }
p "c".guarded { |x| break 9 }
y = [1, 2, 3].each_twice { |e| break e * 10 if e == 2 }
p y
p [4].each_twice { |e| e }
def m = "d".twice { |x| break :out }
p m
p "a".block_mutation { |x| break 1 if ARGV.size > 99; x + "!" }
