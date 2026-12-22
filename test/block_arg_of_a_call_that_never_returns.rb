# A `&` operand that is a call of a method that always raises: the
# operand runs before the call, so its exception is what the call answers.
def stop
  raise "stop"
end

def stop_arg = raise(ArgumentError, "arg")

def side(x)
  puts "side #{x}"
  x
end

def takes(*a, &b) = b ? :block : :none

class Base
  def m(*a, &b) = b ? :block : :none
  def y(x) = yield(x)
end

class Kid < Base
  def m(*a, &b) = super(&stop)
  def y(x) = super(x, &stop_arg)
end

def try
  p yield
rescue => e
  p [e.class, e.message]
end

try { [1, 2].count(&stop) }
try { (1..3).count(&stop) }
try { [1, 2].count(1, &stop) }
try { [1].count(side(2), &stop) }
try { [1, 2].find_index(&stop_arg) }
try { Array.new(2, &stop) }
try { takes(&stop) }
try { takes(side(1), &stop) }
try { Kid.new.m }
try { Kid.new.y(1) }
try { Base.new.y(1, &stop) }
