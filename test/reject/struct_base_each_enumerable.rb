# Enumerable's each_with_index on a Struct whose base writes each.
class Opts < Struct
  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end
end
S1 = Opts.new(:a, :b)
p S1.new(1, 2).each_with_index.to_a
