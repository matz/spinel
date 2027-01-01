# spinel: int64
BIG = 9223372036854775808

def maybe_big(x)
  return BIG if x == 9
  return (if x == 3 then 1 end)
end

[1, 3, 9].each do |k|
  begin
    p maybe_big(k).inspect((puts "base"; 16))
  rescue => e
    p e.class
  end
  begin
    p maybe_big(k).inspect((puts "invalid"; :bad))
  rescue => e
    p e.class
  end
end

begin
  p maybe_big(1).to_s((puts "to_s"; nil))
rescue => e
  p e.class
end
begin
  p maybe_big(1).inspect((raise "argument"))
rescue => e
  p e.message
end
