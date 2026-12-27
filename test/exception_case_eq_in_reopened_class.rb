# === of a rescued exception, explicit or as a `when`, calls the === its class
# defines, then its ==, the nearest reopening up the ancestry included.
class StandardError
  def ===(o) = o == :std
end
class ArgumentError
  def ==(o) = o == 1
end
class Own < StandardError
  def ==(o) = o == :own
end
class Nilly < StandardError
  def ===(o) = o == 5 ? 1 : nil
end
[ArgumentError, Own, Nilly, RuntimeError, NotImplementedError].each do |k|
  begin
    raise k, "a"
  rescue Exception => x
    p [k, x === :std, x == :std, x === 1, x == 1, x === :own, x == :own, x === 5, x === x]
    r = [:std, 1, :own, 5].map do |v|
      case v
      when x then :hit
      else :miss
      end
    end
    p r
  end
end
