# Both conversions may run Ruby code before setbyte writes the byte.
class ByteOperand
  def initialize(string, value, action)
    @string, @value, @action = string, value, action
  end

  def to_int
    p @value
    @string.freeze if @action == :freeze
    @string << "d" if @action == :append
    @string.replace("a") if @action == :shrink
    @string.clear if @action == :clear
    @value
  end
end

[:plain, :index, :byte, :frozen, :past_end, :append, :shrink, :clear].each do |mode|
  s = +"abc"
  s.freeze if mode == :frozen
  i = ByteOperand.new(s, mode == :past_end ? 3 : -1, mode == :index ? :freeze : nil)
  v = ByteOperand.new(s, 90, mode == :byte ? :freeze : mode)
  begin
    p s.setbyte(i, v).equal?(v)
  rescue IndexError, FrozenError => e
    p e.class
  end
  p [s, s.frozen?]
end
