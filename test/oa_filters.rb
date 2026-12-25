class A
  attr_reader :n
  def initialize(n) = (@n = n)
  def gone? = @n.odd?
  def to_s = "A#{@n}"
end
class G
  def initialize = (@a = (1..6).map { |i| A.new(i) })
  def clear_in_block
    @a.each { |x| x.n }
    @a.reject! { |x| @a.clear if x.n == 3; x.gone? }
    @a.map(&:n)
  end
  def push_in_block
    @a.each { |x| x.n }
    @a.select! { |x| @a << A.new(x.n + 10) if x.n == 2 && @a.size < 8; true }
    @a.map(&:n)
  end
  def break_in_block
    @a.each { |x| x.n }
    r = @a.reject! { |x| break :broke if x.n == 4; x.gone? }
    [r, @a.map(&:n)]
  end
  def raise_in_block
    @a.each { |x| x.n }
    begin
      @a.reject! { |x| raise "boom" if x.n == 4; x.gone? }
    rescue => e
      e.message
    end
    @a.map(&:n)
  end
  def copy_alias
    @a.each { |x| x.n }
    b = @a.select { |x| x.n > 2 }
    b << A.new(99)
    c = @a.reject { |x| x.n > 2 }
    c.each { |x| x.n }
    [@a.size, b.size, c.size, b.map(&:n)]
  end
  def val_used
    @a.each { |x| x.n }
    r = @a.select! { |x| true }
    r2 = @a.reject! { |x| false }
    [r.nil?, r2.nil?]
  end
  def nested
    @a.each { |x| x.n }
    @a.reject! { |x| [1, 2].any? { |y| x.n == y } }
    @a.map(&:n)
  end
  def mutate_elem
    @a.each { |x| x.n }
    @a.select! { |x| x.instance_variable_set(:@n, x.n * 2); x.n > 4 }
    @a.map(&:n)
  end
  def frozen
    @a.each { |x| x.n }
    @a.freeze
    begin; @a.reject! { |x| x.gone? }; rescue => e; e.class; end
  end
end
%i[clear_in_block push_in_block break_in_block raise_in_block copy_alias val_used nested mutate_elem frozen].each do |m|
  p [m, G.new.send(m)]
end
