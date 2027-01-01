require "resolv"

txt = Resolv::DNS::Resource::IN::TXT.new("one", "", "two")
same = Resolv::DNS::Resource::IN::TXT.new("one", "", "two")
p txt.strings, txt.data, txt.ttl
p txt == same, txt.eql?(same), txt.hash == same.hash
p({ txt => "found" }[same])
p txt == Resolv::DNS::Resource::IN::TXT.new("onetwo")
p txt == Resolv::DNS::Resource::TXT.new("one", "", "two")
p txt == nil
p Resolv::DNS::Resource::IN::TXT::TypeValue, Resolv::DNS::Resource::IN::TXT::ClassValue
info = Resolv::DNS::Resource::IN::HINFO.new("arm64", "unix")
p info.cpu, info.os, info == txt
p info == Resolv::DNS::Resource::IN::HINFO.new("arm64", "unix")
p Resolv::DNS::Resource::HINFO::TypeValue
[0, 127, 128, 255].each do |flags|
  caa = Resolv::DNS::Resource::IN::CAA.new(flags, "issue", "example.test")
  p caa.flags, caa.tag, caa.value, caa.critical?
end
p Resolv::DNS::Resource::IN::CAA::TypeValue
[["x", "t"], [-1, "t"], [256, "t"], [0, ""], [0, "a" * 16]].each do |flags, tag|
  begin
    Resolv::DNS::Resource::CAA.new(flags, tag, "x")
  rescue ArgumentError => e
    puts e.message
  end
end
