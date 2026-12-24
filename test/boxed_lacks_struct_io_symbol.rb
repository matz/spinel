vals = [Struct.new(:a).new(1), $stdout, :sym]
vals.each do |v|
  r = []
  r << (v.length rescue $!.class)
  r << (v.empty? rescue $!.class)
  r << (v.last rescue $!.class)
  r << (v.join rescue $!.class)
  r << (v.include?(1) rescue $!.class)
  puts r.map { |x| x.to_s.sub(/0x\h+/, "") }.join(" | ")
end
