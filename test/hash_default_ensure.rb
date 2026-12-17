# spinel: gc-stress
h = Hash.new do |hash, key|
  begin
    next 42 if key == :answer
    key.to_s
  ensure
    puts :cleanup
  end
end
p h[:answer], h[:other]
h = Hash.new { |hash, key| begin; next [key]; ensure; GC.start; end }
p h[:missing]

AliasHash = Hash
h = AliasHash.new { |hash, key| begin; next [key]; ensure; GC.start; end }
p h[:alias]

def forwarded(&block) = Hash.new(&block)
begin
  h = forwarded { |hash, key| begin; next [key]; ensure; GC.start; end }
  p h[:forwarded]
ensure
  puts :outer
end

1.times do
  h = Hash.new { |_, key| begin; key.to_s; ensure; puts :cleanup; end }
  p h[:inside]
end

h = Hash.new do |hash, key|
  begin
    next [key, "ok"] if key
    :other
  ensure
    GC.start
    GC.start
  end
end
p h[2]

h = Hash.new do |_, key|
  begin
    next [key]
  ensure
    GC.start
    next if key == :discard
    next :replacement if key == :replace
  end
end
p h[:discard], h[:keep], h[:replace]
p Hash.new { |_, key| begin; next 42; ensure; next; end }[:x]
