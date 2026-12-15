# File.stat answers a File::Stat as the kind of an IO, and instance_method
# an UnboundMethod as the kind of a Method, so --emit-rbs writes such a
# value as either class.
class A
  def hi = 1
end
def st = File.stat(__FILE__)
def err = $stderr
def um = A.instance_method(:hi)
def bm = A.new.method(:hi)
p st.size > 0
p err.fileno
p um.name
p bm.call
