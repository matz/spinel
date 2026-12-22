# `alias include a1` in `class << self` of a class defined under an `if`: the
# body's later `include M` runs a1, as in a class defined at the top level.
module M; def hi = :m; end
if ARGV.empty?
  class Two
    class << self
      def a1(m) = puts("a1 #{m}")
      alias include a1
    end
    include M
  end
end
p Two.new.respond_to?(:hi)
