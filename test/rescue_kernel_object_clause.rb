# Each exception is a Kernel, an Object and a BasicObject, so a rescue
# clause of one takes it, under an alias of one too.
O = Kernel
P = Q = Object
R = S = BasicObject

def run(n)
  yield
rescue Exception => e
  puts "#{n} fell #{e.class}"
end

run(1) { begin; raise "x"; rescue Kernel; puts "kernel"; end }
run(2) { begin; raise NotImplementedError; rescue ::Object; puts "object"; end }
run(3) { begin; raise "x"; rescue BasicObject => e; puts e.message; end }
run(4) { begin; raise "x"; rescue O; puts "alias"; end }
run(5) { begin; raise "x"; rescue ArgumentError, P => e; puts e.class; end }
run(6) { begin; raise "x"; rescue R; puts "chain"; end }
run(7) { begin; nil.nope; rescue Kernel => e; puts e.class; end }
run(8) { begin; 1 / ARGV.size; rescue O => e; puts e.message; end }
run(9) { begin; missing_name; rescue Object => e; puts e.class; end }
run(10) { begin; raise Exception, "y"; rescue ArgumentError; puts "no"; rescue Kernel => e; puts e.message; end }

# a constant of that name holding another class takes that class alone
class ArgumentError; end
module M
  Object = ArgumentError
  def self.t
    begin; raise "x"; rescue Object; puts "no"; end
  rescue RuntimeError => e
    puts "fell #{e.message}"
  end
end
M.t

module Held
  Kernel = IOError
  BasicObject = nil
  def self.q
    raise "v"
  rescue Object
    puts "object"
  end
  def self.r
    raise "v"
  rescue Kernel
    puts "no"
  end
  def self.s
    raise "v"
  rescue BasicObject
    puts "no"
  end
end
Held.q
begin; Held.r; rescue RuntimeError => e; puts "fell #{e.message}"; end
begin; Held.s; rescue TypeError => e; puts e.message; end
p M::Object
begin
  begin; raise "v"; rescue M::Object; puts "no"; end
rescue RuntimeError => e
  puts "fell #{e.message}"
end
begin; raise ArgumentError, "a"; rescue M::Object => e; puts e.message; end
