module M; def hi = :m; end
module N; def ho = :n; end
if ARGV.empty?
  class Two
    class << self
      def a1(m) = puts("a1 #{m}")
      alias include a1
    end
    include M
  end
  p Two.new.respond_to?(:hi)

  class Three
    class << self
      def p1(m) = puts("p1 #{m}")
      alias prepend p1
    end
    prepend N
  end
  p Three.ancestors.include?(N)
end

if ARGV.size > 99
  class Four
    class << self
      def a2(m) = puts("a2 #{m}")
      alias include a2
    end
  end
end
class Four
  include M
end
p Four.new.respond_to?(:hi)
