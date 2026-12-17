# A subclass with its own exception class method, defined under a
# condition: a raise of its superclass asks no presence of it, and a raise
# of it calls its exception, whose super reaches the superclass's.
class A < StandardError
  def self.exception(m = "d") = super("a:" + m)
end
[1].each { raise A, "x" rescue p $!.message }
if ARGV.empty? then class C < A
  def self.exception(m = "d") = super
end end
[1].each { raise C, "x" rescue p $!.message }
k = [A, C][ARGV.size]
begin; raise k, "y"; rescue => e; p e.class, e.message; end
if ARGV.size > 5 then class D < A
  def self.exception(m = "d") = super("d:" + m)
end end
[1].each { raise A, "z" rescue p $!.message }
begin; raise D, "w"; rescue NameError => e; p e.message; end
