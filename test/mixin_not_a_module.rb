# A mixin of what is no module raises where it runs, and mixes in nothing.
module M; def m = :m; end
class K; end
CC = 3
NL = nil
ST = "s".freeze
AL = CC

def try
  yield
  puts "no raise"
rescue TypeError, NameError => e
  puts "#{e.class}: #{e.message}"
end

begin
  class A1; puts "body"; include CC; puts "not reached"; end
rescue TypeError => e
  puts e.message
end
begin
  class A2; extend NL; end
rescue TypeError => e
  puts e.message
end
begin
  class A3; prepend ST; end
rescue TypeError => e
  puts e.message
end
begin
  class A4; include AL; end
rescue TypeError => e
  puts e.message
end
begin
  class A5; include K; end
rescue TypeError => e
  puts e.message
end
begin
  class A6; include 1.5; end
rescue TypeError => e
  puts e.message
end
begin
  module A7; include CC; end
rescue TypeError => e
  puts e.message
end
begin
  class A8; class << self; include CC; end; end
rescue TypeError => e
  puts e.message
end
begin
  class A9; LIMIT = :x; include LIMIT; end
rescue TypeError => e
  puts e.message
end

# every argument is checked before one is mixed in, the first that fails is named
begin
  class B1; include M, CC, K; end
rescue TypeError => e
  puts e.message
end
p B1.include?(M)
begin
  class B2; include K, CC; end
rescue TypeError => e
  puts e.message
end
# ...and every one is read before any is checked
begin
  class B3; include CC, Missing; end
rescue NameError => e
  puts e.message
end

# in a class built by a call
try { Class.new(K) { include CC } }
try { Class.new(K) { def x = 1; include M, K } }
try { Module.new { extend CC } }
begin
  C1 = Class.new(K) { include CC }
rescue TypeError => e
  puts e.message
end
p defined?(C1)

# where the mixin does not run, nothing raises
def unused = Class.new(K) { include CC }
d = Class.new(K) { include K } if ARGV.size > 3
class D1
  include CC if ARGV.size > 3
  begin
    include CC
  rescue TypeError => e
    puts "rescued: #{e.message}"
  end
  def x = 1
end
p D1.new.x, d

# a module of the name in a nearer scope is the one mixed in
module N
  module CC; def c = :c; end
  class E1; include CC; end
end
p N::E1.new.c

# a constant set again by const_set holds a module by the time of the call
module Late; def late = :late; end
SET = 3
REMOVED = 3
Object.const_set(:SET, Late)
Object.send(:remove_const, :REMOVED)
Object.const_set(:REMOVED, Late)
Class.new { include SET }
[Module.new { prepend REMOVED }]
def set_in_method = Class.new { include SET }
set_in_method
puts "set again"

# a module's other name, written by a path
::ROOTED = Late
Object::PATHED = Late
class F1; include ROOTED; end
class F2; extend PATHED; end
p F1.new.late, F2.late, Class.new { include PATHED }.new.late

# main has no prepend
begin
  prepend Late, 3
rescue NoMethodError => e
  puts e.message
end
