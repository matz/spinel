# blocks that change self in a class method
class Other
  def zzz = "Other#zzz"
  def self.yyy = "Other.yyy"
end
class K
  def self.method_missing(n, *a) = "hook #{n}"
  def self.a = Other.new.instance_eval { zzz }
  def self.b = Other.instance_eval { yyy }
  def self.c = Other.class_eval { yyy }
  def self.d = Other.new.instance_exec(1) { |x| zzz }
  def self.e = [1].map { zzz }
  def self.f = proc { zzz }.call
  def self.g
    x = -> { zzz }
    x.()
  end
  def self.run(&b) = Other.new.instance_eval(&b)
  def self.h = run { zzz }
end
puts K.a, K.b, K.c, K.d, K.e.inspect, K.f, K.g, K.h
