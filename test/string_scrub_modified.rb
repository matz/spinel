# A replacement block may edit bytes in place. Changing the buffer or
# length stops the walk before the next yield or replacement conversion.
s = +"a\xffb"
begin
  p s.scrub(&proc { s << "z" * 1024; "?" })
rescue RuntimeError => e
  p e.message
end

t = +"a\xffb"
p t.scrub { t.setbyte(2, 90); "?" }

u = +"a\xffb"
begin
  p u.scrub { u << "z"; 1 }
rescue StandardError => e
  p [e.class.name, e.message]
end

[+"a\xffb", :other].each do |v|
  next unless v.is_a?(String)
  blk = proc { v.clear; "?" }
  begin
    p v.scrub(&blk)
  rescue RuntimeError => e
    p e.message
  end
end
