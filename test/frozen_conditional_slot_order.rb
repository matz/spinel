class Counter
  attr_accessor :n, :tag, :items

  def initialize(n)
    @n = n
    @tag = :start
    @items = [1]
  end
end

full = Counter.new(7).freeze
empty = Counter.new(nil)
begin
  full.n &&= (p :right; 8)
rescue => e
  p e.class
end
begin
  p (full.tag &&= (p :divide; 1 / 0; :after))
rescue => e
  p e.class
end
begin
  p (empty.n ||= (p :fill; empty.freeze; 9))
rescue => e
  p e.class
end
p full.n
p full.tag
p empty.n
p (empty.n &&= (p :skip; 3))
p (full.n ||= (p :skip; 3))

bag = Counter.new(2)
begin
  bag.items &&= (p :array; bag.freeze; GC.start; [2])
rescue => e
  p e.class
end
p bag.items
begin
  bag.items &&= (p :mixed; GC.start; [1, :ok])
rescue => e
  p e.class
end
p bag.items

class Wide
  def run
    @n = 1 << 80
    freeze
    begin
      p (@n &&= (p :missing; [2][1]))
    rescue => e
      p e.class
    end
    p @n
  end
end
Wide.new.run
# A skipped call has no usable result type. It still has to compile.
bag.items ||= bag.unavailable
p bag.items
