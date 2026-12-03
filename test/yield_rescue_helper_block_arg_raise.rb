# a yield-rescue helper given blocks of different value types, one of them
# a call whose `&` argument cannot become a block, in a program with a
# class of its own defining to_proc: the TypeError is raised and rescued
class ToP
  def to_proc = proc { |a, b| b <=> a }
end
def t = (yield rescue [$!.class, $!.message])
def t2; yield; rescue => e; [e.class, e.message]; end
xs = [3, 1, 2]
p t { xs.sort(&ToP.new) }
p t { xs.each(&[1]) }
p t { xs.min(&ToP.new) }
p t2 { xs.sort(&ToP.new) }, t2 { xs.each(&[1]) }, t2 { xs.min(&ToP.new) }
p((xs.map(&[1]) rescue [$!.class, $!.message]))
p((xs.select(&1) rescue [$!.class, $!.message]))
p xs.max(&ToP.new), xs.sort(&ToP.new)
