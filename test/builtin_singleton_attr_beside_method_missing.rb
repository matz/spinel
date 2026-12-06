# A bare or self. call in a class method of a reopened runtime class
# (Time, String) reads its singleton attr_accessor, also where another
# class of the program defines an instance method_missing.
class W
  def method_missing(name, *args) = [:w, name]
  def respond_to_missing?(*) = true
end
class K
  def self.method_missing(name, *args) = [:k_class, name]

  def method_missing(name, *args) = [:k_inst, name]
  def run = self.yy
end
p K.new.run, W.new.qq
class Time
  class << self
    attr_accessor :zd
    def zone = zd
    def zone2 = self.zd

  end
end
Time.zd = :utc
p Time.zone, Time.zone2
class String
  class << self
    attr_reader :tag
    def tagged = tag
  end
end
p String.tagged
