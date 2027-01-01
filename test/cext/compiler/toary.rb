require_relative "toary"
class ImplicitList
  private
  def to_ary = [:converted]
end

class ExplicitList
  def to_a = [:explicit]
end

class NilList
  def to_ary = nil
end

class WrongList
  def to_ary = 1
end

source = [1, 2]
p ArrayConvert.convert(source).equal?(source)
p ArrayConvert.convert(nil)
p ArrayConvert.convert(ImplicitList.new)
explicit = ExplicitList.new
p ArrayConvert.convert(explicit).first.equal?(explicit)
empty = NilList.new
p ArrayConvert.convert(empty).first.equal?(empty)
p ArrayConvert.once([:first, :second])
begin
  p ArrayConvert.convert(WrongList.new)
rescue TypeError => e
  p e.message
end
