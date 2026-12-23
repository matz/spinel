class Arrow; attr_reader :x; def initialize(x) = (@x = x); def gone? = @x > 1; end
class Array
  def reject!(&b) = (puts "own reject!"; self)
  def select(&b) = (puts "own select"; self)
  def filter!(&b) = (puts "own filter!"; nil)
end
class G
  def initialize; @a = [Arrow.new(1), Arrow.new(2), Arrow.new(3)]; end
  def update
    @a.each { |x| x }
    @a.reject! { |x| x.gone? }
    @a.filter! { |x| x.gone? }
    s = @a.select { |x| x.gone? }
    @a.size
  end
end
p G.new.update
