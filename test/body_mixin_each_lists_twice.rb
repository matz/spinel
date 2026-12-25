# a second list is read after the first one was written out
module Walk
  def each
    yield 1
  end
end
class Other
  include Walk
  include Enumerable
end
module A; def a = 1; end
module B; def b = 2; end
module C; def c = 3; end
class K
  [A].freeze.each { |m| include m }
end
class L
  [B].freeze.each { |m| include m }
end
class M
  LIST = [C, A].freeze
  include(*LIST)
end
class N
  [B, C].freeze.each { |m| include m }
end
p K.new.a, L.new.b, M.new.a + M.new.c, N.new.b + N.new.c, Other.new.to_a
