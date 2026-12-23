# respond_to? of a name the run computes does not count a method that a
# later reopening of the class defines.
class L
  def early = 1
end
class M < L; end

NAMES = %w[early a b to_s]
x = NAMES[ARGV.size + 1]

p %w[early a b to_s].map { |n| L.new.respond_to?(n) }
p %w[early a b to_s].map { |n| M.new.respond_to?(n) }
p L.new.respond_to?(x), M.new.respond_to?(x)
NAMES.each { |n| print L.new.respond_to?(n), " " }
puts

class L
  def a = 1
  attr_reader :b
  def early = 2
end

p %w[early a b to_s].map { |n| L.new.respond_to?(n) }
p %w[early a b to_s].map { |n| M.new.respond_to?(n) }
p L.new.respond_to?(x), M.new.respond_to?(x)

def later(n) = L.new.respond_to?(n)
p later("a"), later("zz")
