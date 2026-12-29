# Enumerable's map on a subclass of a Struct whose base writes each.
class Opts < Struct
  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end
end
S1 = Opts.new(:a, :b)
class S2 < S1; end
p(S2.new(1, 2).map { |*z| z })
