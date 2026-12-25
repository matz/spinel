# A method body whose call runs on both sides of a remove_method meets the
# removed method before it, and what the lookup finds next after it.
def failure
  yield
rescue NoMethodError => e
  e.message
end

class Plain
  def m(x) = x + 1
  def self.t(x) = new.m(x)
end
p Plain.t(1)
class Plain; remove_method :m; end
p failure { Plain.t(1) }
p((Plain.t(1) rescue :rescued))
class Plain; def m(x) = x * 10; end
p Plain.t(1)

class Parent; def m = :parent; end
class Child < Parent
  def m = :child
  def self.t = new.m
end
p Child.t
class Child; remove_method :m; end
p Child.t

module Mixed; def m = :module; end
class Including
  include Mixed
  def m = :own
  def self.t = new.m
end
p Including.t
class Including; remove_method :m; end
p Including.t

class Missing
  def m = 1
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(*) = true
  def self.t = new.m
end
p Missing.t
class Missing; remove_method :m; end
p Missing.t

class Side
  def self.s = 1
  def self.t = s
end
p Side.t
class << Side; remove_method :s; end
begin
  Side.t
rescue NameError => e
  puts e.class, e.message
end

class Reader
  attr_accessor :m
  def initialize = @m = 3
  def self.t = new.m
  def self.w = (new.m = 4)
end
p Reader.t, Reader.w
class Reader; remove_method :m, :m=; end
p failure { Reader.t }, failure { Reader.w }

class Undefined
  attr_reader :m
  def initialize = @m = 3
  def self.t = new.m
end
p Undefined.t
class Undefined; undef_method :m; end
p failure { Undefined.t }

class String; def shout = upcase + "!"; end
def shout_it = "a".shout
p shout_it
class String; remove_method :shout; end
p failure { shout_it }

class Block
  def m = yield(1)
  def self.t = new.m { |x| x + 1 }
end
p Block.t
class Block; remove_method :m; end
p failure { Block.t }
