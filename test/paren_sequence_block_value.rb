# spinel: gc-stress
def show(i, &block)
  p (puts :before; block.call(i))
end

show(0) { |i| [1][i] }
show(1) { |i| [1.2][i] }
show(0) { |i| [+"a"][i] }

def letters(i)
  "a#{i}".."z#{i}"
end

p (puts :range; letters(Object.new.instance_exec { 7 })).cover?((puts :after; Object.new.instance_exec { GC.start; 12 }).to_s)
