# spinel: int64
# step with a block on a boxed Bignum
Big = 2**70
Got = []
def got = (r = Got.dup; Got.clear; r)
pr = proc { |x| Got << x }

[Big, -Big, "s", nil].each do |r|
  r.step(Big + 2, Big) { |x| Got << x }
  p got
  r.step(Big - 2, -1) { |x| Got << x }
  p got
  p r.step(Big + 9) { |x| break x - r if x > r + 2 }
  r.step(Big.to_f, Big.to_f) { |x| Got << x }
  r.step(Big + 1r, Big + 0r) { |x| Got << x }
  p got
  r.step { |x| Got << x; break if Got.size > 1 }
  r.step(Big + 1, Big, &pr)
  r.step(by: Big, to: Big + Big) { |x| Got << x }
  p got
  p r.step(0, Big) { }.equal?(r)
  begin
    r.step(Big, 0) { }
  rescue ArgumentError => e
    puts e.message
  end
  r.step("x", 1) { }
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
