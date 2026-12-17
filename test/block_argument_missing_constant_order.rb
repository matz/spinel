begin
  Missing.new(puts(:arg), &(puts :block; nil))
rescue => e
  p e.class, e.message
end
begin
  ::Missing.new(puts(:arg), &(puts :block; nil))
rescue => e
  p e.class, e.message
end
begin
  Missing.some(puts(:arg), &(puts :block; nil))
rescue => e
  p e.class, e.message
end

begin
  Later.some(puts(:arg), &(puts :block; nil))
rescue NameError => e
  p e.class, e.message
end
begin
  Later.new(puts(:arg), &(puts :block; nil))
rescue NameError => e
  p e.class, e.message
end
class Later
  def self.some(x, &block) = puts(:call)
end
Later.some(puts(:arg), &(puts :block; nil))
