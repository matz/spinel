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
