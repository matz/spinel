# The method_defined? kin with a name only the run knows answer the
# visibility the method has where the call runs: a word a class method has
# run by then, or a class-body word a later statement makes.
class K
  def kb = :kb
  def ja = 1
  def jb = 2
  def self.hide = private(:kb)
  def self.hide2 = private([:ja, :jb])
end
m = :kb
m = nil if ARGV.size > 99
p K.private_method_defined?(m), K.public_method_defined?(m), K.method_defined?(m)
K.hide
p K.private_method_defined?(m), K.public_method_defined?(m), K.method_defined?(m)
p K.private_method_defined?(:kb)
n = "jb"
n = nil if ARGV.size > 99
p K.private_method_defined?(n), K.private_method_defined?(n, false)
K.hide2
p K.private_method_defined?(n), K.private_method_defined?(n, false), K.public_method_defined?(n)

class L
  def lb = :lb
end
q = :lb
q = nil if ARGV.size > 99
p L.private_method_defined?(q), L.public_method_defined?(q)
class L
  private :lb
end
p L.private_method_defined?(q), L.public_method_defined?(q)
begin
  K.private_method_defined?(m.nil? ? :kb : nil)
rescue TypeError => e
  p e.class
end
