begin
  unless ''.respond_to? :lines
    class String
      def lines = self
    end
  end
  p 'a'.lines
end

x = begin
  unless 1.respond_to? :abs
    class Integer
      def abs = :mine
    end
  end
  (-3).abs
end
p x

y = begin
  if 1.respond_to? :abs
    class Integer
      def zz = :zz
    end
  end
  3.zz
end
p y

def a() 1 end
n = ARGV.size
v = if n == 0
  alias b a
  b + 10
else
  0
end
p v

class K
  def k = 1
end
w = begin
  if n > 5
    class K
      def k = 2
    end
  end
  K.new.k
end
p w

def jj = 1
r = if n == 0
  def jj = 2
end
s = begin
  if n == 0
    def kk = 3
  else
    private def kk = 4
  end
end
t = if n > 5
  def jj = 5
end
p r, s, t, jj, kk
