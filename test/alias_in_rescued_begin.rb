# An alias in a begin body with a rescue clause makes its method, as a bare
# one does: it was dropped, and a call of the new name raised NoMethodError.

class Base
  def hello = "hello"
end

# the common guard around an alias
class Guarded < Base
  def m = 1
  attr_reader :at

  def initialize = @at = 5

  begin
    alias n m
  rescue NameError
    puts "not reached"
  end
  begin
    alias_method :hi, :hello
  rescue NameError
    puts "not reached"
  end
  begin
    alias text to_s
  rescue StandardError
    puts "not reached"
  end
  begin
    alias pos at
  rescue NameError
    puts "not reached"
  end
end
g = Guarded.new
p g.n, g.hi, g.text.class, g.pos
p g.respond_to?(:n), Guarded.method_defined?(:hi)

# more than one alias in the body, one of them of the other
class Several
  def m = 1
  def w = 2
  begin
    alias a m
    alias b a
    alias c w
  rescue NameError
    puts "not reached"
  end
end
p Several.new.a, Several.new.b, Several.new.c

class SeveralCalls
  def m = 1
  begin
    alias_method :a, :m
    alias_method :b, :m
  rescue NameError => e
    puts e.message
  end
end
p SeveralCalls.new.a, SeveralCalls.new.b

# the class body's own rescue clause
class BodyRescue
  def m = 1
  alias n m
  alias o m
rescue NameError
  puts "not reached"
end
p BodyRescue.new.n, BodyRescue.new.o

module Mixed
  def m = :mixed
  begin
    alias n m
  rescue NameError
    puts "not reached"
  end
end
class UsesMixed
  include Mixed
end
p UsesMixed.new.n

class Single
  def self.m = :single
  class << self
    begin
      alias n m
    rescue NameError
      puts "not reached"
    end
  end
end
p Single.n

class String
  begin
    alias shout upcase
  rescue NameError
    puts "not reached"
  end
end
p "a".shout

def top = :top
begin
  alias top_again top
rescue NameError
  puts "not reached"
end
p top_again

# a later def of either name
class Later
  def m = 1
  begin
    alias n m
    alias o m
  rescue NameError
    puts "not reached"
  end
  def m = 2
  def o = 3
end
p Later.new.n, Later.new.m, Later.new.o

# an original nothing answers raises there, and skips the alias after it
class Missing
  def m = 1
  begin
    alias n zork
    alias o m
  rescue NameError => e
    puts e.message
  end
end
p Missing.new.respond_to?(:n), Missing.new.respond_to?(:o)

# a def after the begin is too late
class TooLate
  begin
    alias n m
  rescue NameError => e
    puts e.message
  end
  def m = 1
end
p TooLate.new.respond_to?(:n), TooLate.new.m
