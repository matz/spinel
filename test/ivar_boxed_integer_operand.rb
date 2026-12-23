# The slot widens to a box. A nullable assignment still answers its operand.
@n = 1 << 80
p (@n = ARGV.empty? ? nil : 3)
@n = 1 << 80
["bad", :bad, 2].each do |rhs|
  begin
    @n += rhs
  rescue TypeError => e
    p e.message
  end
  p @n
end

# A nil operand can also reach an unboxed Bignum slot. Check the
# operator before the store and leave the old value intact on failure.
@wide = 1 << 80
begin
  @wide *= nil
rescue TypeError => e
  p e.message
end
p @wide
