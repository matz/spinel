# calls the hook must not take
def top = "top"
class K
  def self.method_missing(n, *a) = "hook #{n}"
  def self.there = "there"
  def self.h1 = there
  def self.h2 = top
  def self.h3 = name
  def self.h4 = format("%d", 3)
  def self.h5 = new.foo
  def foo = "foo"
  attr_accessor :acc
  class << self
    attr_accessor :conf
    def h6 = conf
    private def priv = "priv"
    def h7 = priv
  end
end
puts K.h1, K.h2, K.h3, K.h4, K.h5, K.h6.inspect, K.h7
# a subclass has the method
class P
  def self.method_missing(n, *a) = "P #{n}"
  def self.h = zzz
end
class Q < P
  def self.zzz = "Q's"
end
puts Q.h
class T
  def self.h = zzz
end
begin
  T.h
rescue NameError => e
  puts e.message
end
class T
  def self.method_missing(n, *a) = "later #{n}"
end
