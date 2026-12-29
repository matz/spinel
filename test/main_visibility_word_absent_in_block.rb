# A visibility word of main in a block given to a method of the program's names
# a method of Object there too: a name Object has no method of raises NameError.
def run_yield = yield
def run_call(&b) = b.call
def run_twice
  yield
  yield
end
def run_on(&b) = run_twice(&b)
def run_if = block_given? ? yield : 3
class Runner
  def go = yield
  def self.go = yield
end

def report
  yield
  puts "no error"
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

report { run_yield { private :absent1 } }
report { run_call { public :absent2 } }
report { run_on { private :absent3 } }
report { run_if { private "absent4" } }
report { Runner.new.go { private :absent5 } }
report { Runner.go { private :absent6 } }
report { run_yield { [1].each { private :absent7 } } }
report { run_yield { private def self.own = 1 } }

# names Object has, and a block that never runs
def ahead = 1
module Mixed
  def mixed = 2
end
class Object
  include Mixed
  attr_accessor :accessed
end
def never(&b) = 0
report { run_yield { private :ahead, :run_call } }
report { run_yield { private :mixed, :accessed } }
report { run_yield { private :puts, :to_s } }
report { never { private :absent8 } }

# names given as Strings and in an Array
report { private [:ahead, :absent9] }
report { private "ahead", "absent10" }
report { run_yield { public [:run_yield, "absent11"] } }
report { private [:ahead, "run_call"] }
