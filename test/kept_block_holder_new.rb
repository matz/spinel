class T; def z = 0; end
class Holder
  def initialize(&b) = @b = b
  def run = @b.call
end
h = Holder.new { T.new.z }
class T; def z = 1; end
p h.run
