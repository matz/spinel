# A visibility word under a condition in a `class << self` body names the
# class's own methods, as one that runs surely there does.
class E
  class << self
    def n = 6
    private :n
    public :n if ARGV.empty?
  end
end
p E.n
class G
  class << self
    def n = 7
    private :n
    (public :n) if ARGV.empty?
  end
end
p G.n
begin
  class J
    def q = 1
    class << self
      private :q if ARGV.empty?
    end
  end
rescue NameError => e
  p e.message
end
