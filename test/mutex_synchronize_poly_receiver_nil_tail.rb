# Mutex#synchronize on a Mutex held in a value of more than one type answers
# its block's value, which may be nil where the block's tail is an Integer
# or a Float that may be.

m = Mutex.new
m = nil if ARGV.size > 99
n = 3
p m.synchronize { n if n > 5 }
p m.synchronize { n if n > 1 }
p m.synchronize { n > 5 ? 1.5 : nil }
p m.synchronize { n > 1 ? 1.5 : nil }

k = [Mutex.new, 1][0]
p k.synchronize { n if n > 5 }
p k.synchronize { n if n > 2 }

class C
  def initialize = (@m = [Mutex.new, 1][0]; @n = 3)
  def maybe = @m.synchronize { @n if @n > 5 }
  def some = @m.synchronize { @n if @n > 1 }
end
p C.new.maybe
p C.new.some
