# A Symbol a method answers through a write as its last statement is
# passed with `&` as a Proc (Symbol#to_proc). The method's value was
# followed to the Symbols it can be only through a plain expression, so
# the write left the Symbol to be called as a Proc.

def first_name(names)
  x = names.first
end
s = first_name([:to_s])
p [1, 2].map(&s)
p [1, 2].map(&first_name([:to_s]))

class Pick
  def take(names) = @last = names.last
end
t = Pick.new.take([:to_s, :succ])
p [1, 2].map(&t)

def plain(names)
  names.first
end
p [3].map(&plain([:to_s]))
