# Process.warmup: true, and the objects of the program stay
kept = Array.new(1000) { |i| "text #{i}" }
p Process.respond_to?(:warmup), Process.warmup, Process.warmup
p kept.size, kept.last
begin
  Process.warmup(1)
rescue ArgumentError => e
  puts e.message
end
