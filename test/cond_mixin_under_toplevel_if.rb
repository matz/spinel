# a conditional include in a class body written inside a top-level if, unless
# or case runs where its condition says so
ON = ENV["SPINEL_NO_SUCH_VAR"].nil?
OFF = !ON
module M
  def m = "M"
end
if ON
  class K
    include M if ON
  end
end
unless OFF
  module T
    class K
      include M unless OFF
    end
  end
end
case ON
when true
  class L
    include M if OFF
  end
end
p K.new.m, T::K.new.m, L.new.respond_to?(:m), K.include?(M)
# a class which mixes a module in twice keeps the include which runs
module M2
  def m = "M2"
end
module E
end
if OFF
  class P
    include E, M2 if ON
  end
else
  class P
    include M2
  end
end
if ON
  class Q
    begin
      raise "q" if respond_to?(:new)
      include M2
    rescue StandardError
      include E
    end
  end
  class Q
    include M2 if ON
  end
end
p P.new.m, Q.new.m
