# A class whose superclass a condition may leave unmade is there only once its header has run: where the read of the
# superclass raises NameError and the program goes on, `defined?` answers nil and a read of the class raises.
module Never
  if ARGV.any?
    class Late
    end
  end
  begin
    class Kid < Late
      A = 1
      def x = 1
    end
  rescue NameError => e
    p e.message
  end
  begin
    class Sub < Kid
    end
  rescue NameError => e
    p e.message
  end
  if ARGV.empty?
    class Here
    end
  end
  begin
    class Ok < Here
      def y = 2
    end
  rescue NameError => e
    p e.message
  end
end
p defined?(Never::Sub), defined?(Never::Kid::A), defined?(Never::Ok), Never::Ok.new.y
def k = Never::Kid.new.x
begin
  k
rescue NameError => e
  p e.message
end
