# A frozen class or module refuses each definition of a later body: FrozenError
# where the statement stands, and the statements behind it do not run.
module M; def m = :m; end
module Hooked
  def self.included(base) = puts("included in #{base}")
end
class C
  def a = 1
  attr_reader :early
  freeze
end
class Shut
  def a = 1
  freeze
end
def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

begin
  class C; puts "in"; def b = 2; puts "not here"; end
rescue => e
  puts "def: #{e.class}: #{e.message}"
end
begin
  class C; def self.b = 2; end
rescue => e
  puts "def self: #{e.class}"
end
begin
  class C; include Hooked; end
rescue => e
  puts "include: #{e.class}"
end
begin
  class C; prepend M; end
rescue => e
  puts "prepend: #{e.class}"
end
begin
  class C; extend M; end
rescue => e
  puts "extend: #{e.class}"
end
begin
  class C; attr_accessor :q; end
rescue => e
  puts "attr_accessor: #{e.class}"
end
begin
  class C; define_method(:x) { 1 }; end
rescue => e
  puts "define_method: #{e.class}"
end
begin
  class C; alias aa a; end
rescue => e
  puts "alias: #{e.class}"
end
begin
  class Shut; private :a; end
rescue => e
  puts "private: #{e.class}"
end
begin
  class Shut; undef_method :a; end
rescue => e
  puts "undef_method: #{e.class}"
end
p C.include?(M), C.include?(Hooked), C.new.respond_to?(:m)

module Mod
  freeze
end
begin
  module Mod; def self.x = 1; end
rescue => e
  puts "#{e.class}: #{e.message}"
end

# frozen from outside, at run time
class Late; def a = 1; end
[Late].each(&:freeze)
begin
  class Late; def b = 2; end
rescue => e
  puts "#{e.class}: #{e.message}"
end

# a class that is not frozen, and a subclass of one that is
class Free; def a = 1; private; def b = 2; end
class Free; def c = 3; end
class Sub < C; def z = 9; end
p Free.new.c, C.frozen?, Free.frozen?, Sub.new.z, Sub.new.a, Late.frozen?
try { raise "end" }
