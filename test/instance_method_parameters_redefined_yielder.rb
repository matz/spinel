# instance_method(name).parameters of a name the run gives, beside a yielding method defined a second time and handed
# a Proc.
class Buf
  def flush(mode = 1)
    yield mode
  end
end

def parameters_of(k, name) = k.instance_method(name).parameters

def use(b, &blk)
  b.flush(1, &blk)
end

b = Buf.new
name = %i[flush x][ARGV.size]
use(b) { |x| p x }

class Buf
  def flush(a, b = 2)
    yield a + b
  end
end

use(b) { |x| p x }
add = proc { |x| p x + 1 }
b.flush(4, &add)
p parameters_of(Buf, name)

# a name a program can spell is the program's
class Buf
  def __spinel_reinit(x) = x
end
p parameters_of(Buf, %i[__spinel_reinit x][ARGV.size])

class Base
  def plain(a, b = 1) = a
end
class Named < Base
  alias_method :"plain#also", :plain
end
p parameters_of(Named, [:"plain#also", :x][ARGV.size])
