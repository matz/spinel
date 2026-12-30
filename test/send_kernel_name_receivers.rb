# exit and rand sent by a run-time name: a class object other than Thread and Random runs Kernel's function, and an
# object with no Kernel, a BasicObject's, raises NoMethodError.
class Plain; end
class Bare < BasicObject; end
class Kid < Bare; end
def go(r, n) = r.__send__(n)
def try(r, n)
  go(r, n)
  puts "ran"
rescue NoMethodError
  puts "NoMethodError"
rescue SystemExit => e
  puts "exit #{e.status}"
end
%w[rand exit].each do |n|
  [Plain.new, Object, Plain, Comparable, Process, 3, Bare.new, Kid.new].each { |r| try(r, n) }
end
try(Random, "rand")
