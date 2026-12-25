class B3
  attr_accessor :n
  def orr; self.n ||= 5; end
end
class S3 < B3
  def n=(v); puts "S3 n=#{v}"; @n = v; end
end
p S3.new.orr
class C3
  attr_accessor :m
  def initialize; @m = 1; end
  def andd; self.m &&= 5; end
end
class D3 < C3
  def m=(v); puts "D3 m=#{v}"; @m = v; end
end
p D3.new.andd
