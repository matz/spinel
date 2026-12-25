require "json"
class L; def to_s; nil; end; end
begin
  puts JSON.generate({L.new => 1}).sub(/0x\h+/, "ADDR")
rescue => e
  p [e.class, e.message]
end
