# A `class X < Struct` base whose each returns to_enum without a block, and
# a class instance variable read through self.class, run on the Struct that
# X.new makes and on its subclasses; a Struct.new class's own each with the
# same guard.
class Opts < Struct
  def self.attrs = (@attrs ||= { timeout: :seconds })

  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end

  def unit(key) = self.class.attrs[key]
end

class ReqOpts < Opts.new(:timeout, :proxy); end

r = ReqOpts.new(5, "p")
r.each { |k, v| p [k, v] }
p r.each.to_a
p r.unit(:timeout), r.unit(:proxy)

S = Struct.new(:width, :height) do
  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end
end

s = S.new(3, 4)
p(s.each { |k, v| p [k, v] })
p s.each.to_a

# A subclass of a named class X.new makes, and its subclass, run the base's
# each, with the guard and without.
class Pairs < Struct
  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end
end

S1 = Pairs.new(:a, :b)
class S2 < S1; end
class S3 < S2; end
p S1.new(1, 2).each.to_a, S2.new(1, 2).each.to_a, S3.new(1, 2).each.to_a
S3.new(1, 2).each { |k, v| p [k, v] }

class Bare < Struct
  def each
    members.each { |key| yield(key, send(key)) }
  end
end

B1 = Bare.new(:a, :b)
class B2 < B1; end
class B3 < B2; end
got = []
B2.new(1, 2).each { |k, v| got << [k, v] }
B3.new(3, 4).each { |k, v| got << [k, v] }
p got
