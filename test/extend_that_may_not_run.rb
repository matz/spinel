# An extend that may not have run: a module defined under a condition, by
# `if defined?(M)` or a rescued begin. Every reader answers as the run did,
# in a program that lists methods too.
class Listed; def listed = 1; end
p Listed.instance_methods.include?(:listed)

module Never; def never = 1; end if ARGV.size > 5
module Made; def made = 2; end if ARGV.size < 5
module Slow; def never = :slow; end

class A; extend Never if defined?(Never); extend Made if defined?(Made); end
class B
  begin
    extend Made
    extend Never
  rescue NameError => e
    puts e.message
  end
end
module C
  begin
    extend Never
  rescue NameError
    extend Slow
  else
    puts "not reached"
  ensure
    puts "ensure"
  end
end
class D
  n = 0
  begin
    n += 1
    extend Made
    raise "again" if n < 3
  rescue RuntimeError
    retry
  end
  puts n
end
class Sub < B; end

def ask(k) = [k.respond_to?(:never), k.respond_to?(:made)]
def try
  yield
rescue NoMethodError => e
  e.message[/undefined method '\w+'/]
end
p A.respond_to?(:never), A.respond_to?(:made), B.respond_to?(:never), B.respond_to?(:made)
p C.respond_to?(:never), D.respond_to?(:made), Sub.respond_to?(:never), Sub.respond_to?(:made)
p ask(A), ask(B), ask(D)
p A.singleton_methods, B.singleton_methods, C.singleton_methods
p A.singleton_class.method_defined?(:never), B.singleton_class.method_defined?(:made)
p defined?(A.never), defined?(B.made), defined?(Never), defined?(Made)
p try { A.never }, try { A.made }, try { B.never }, try { B.made }, try { C.never }, try { Sub.made }
p A.is_a?(Made), B.is_a?(Made), D.is_a?(Slow)

# a name only the run knows
%w[never made listed].each do |n|
  p [n, A.respond_to?(n), B.respond_to?(n), C.respond_to?(n), Sub.respond_to?(n)]
end

# an extend after a raise, asked by a String and by a Method
module Brings; def brought = 1; end
class Raised
  begin
    raise "early"
    extend Brings
  rescue StandardError => e
    puts e.message
  end
end
module RaisedModule
  begin
    raise "early"
    extend Brings
  rescue StandardError
  end
end
module Asked; extend Brings if ARGV.size > 5; end
module Extended; extend Brings if ARGV.size < 5; end
p Raised.respond_to?(:brought), Raised.respond_to?("brought"), Raised.respond_to?("brought", true)
p Raised.singleton_class.method_defined?("brought"), Extended.singleton_class.method_defined?("brought")
[RaisedModule, Asked, Extended].each { |k| p k.respond_to?("brought") }
def reason
  yield
rescue NameError => e
  e.message
end
p reason { Raised.method(:brought).call }, reason { RaisedModule.method(:brought).call }

# a method its module removes after the extend
module Dropped; def dropped = 2; end
module Drops
  begin
    extend Dropped
    raise "late"
  rescue StandardError
  end
end
module Dropped; remove_method :dropped; end
p Drops.respond_to?(:dropped)
p reason { Drops.dropped }
