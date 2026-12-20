# super in an each below a Struct base's hand-written each.
class Opts < Struct
  def each
    return to_enum(:each) unless block_given?

    members.each { |key| yield(key, send(key)) }
  end
end
S1 = Opts.new(:a)
class S2 < S1
  def each = super
end
p S2.new(1).each.to_a
